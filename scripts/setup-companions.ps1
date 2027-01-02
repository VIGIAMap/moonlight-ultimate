param(
    [switch]$InstallSunshine,
    [switch]$AutoConfigSunshine,
    [switch]$InstallTailscale,
    [string]$LogPath = ""
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if ([string]::IsNullOrWhiteSpace($LogPath)) {
    $LogPath = Join-Path ([System.IO.Path]::GetTempPath()) "LuarPlay-companions-setup.log"
}

try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
} catch {}

try {
    "[" + (Get-Date -Format "o") + "] Luar Play companions setup started (Sunshine=$InstallSunshine, AutoConfig=$AutoConfigSunshine, Tailscale=$InstallTailscale)" |
        Set-Content -LiteralPath $LogPath -Encoding UTF8
} catch {}

function Write-CompanionLog([string]$Message) {
    $line = "[" + (Get-Date -Format "o") + "] " + $Message
    Write-Output $line
    try {
        Add-Content -LiteralPath $LogPath -Value $line -Encoding UTF8
    } catch {}
}

function Find-WingetPath {
    $cmd = Get-Command winget.exe -ErrorAction SilentlyContinue
    if ($cmd -and $cmd.Source -and (Test-Path -LiteralPath $cmd.Source -PathType Leaf)) {
        return $cmd.Source
    }
    try {
        $candidates = Get-ChildItem -Path "C:\Program Files\WindowsApps\Microsoft.DesktopAppInstaller_*\winget.exe" -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending
        if ($candidates -and $candidates.Count -gt 0) {
            return $candidates[0].FullName
        }
    } catch {}
    return $null
}

function Test-AllowedHttpsUrl([string]$Url, [string[]]$AllowedHosts) {
    try {
        $uri = [Uri]$Url
        if ($uri.Scheme -ne "https") {
            return $false
        }
        $hostLower = $uri.Host.ToLowerInvariant()
        foreach ($allowed in $AllowedHosts) {
            if ($hostLower -eq $allowed.ToLowerInvariant()) {
                return $true
            }
        }
    } catch {}
    return $false
}

function Test-PeHeader([string]$FilePath) {
    try {
        $fs = [System.IO.File]::OpenRead($FilePath)
        try {
            if ($fs.Length -lt 1024) {
                return $false
            }
            $b0 = $fs.ReadByte()
            $b1 = $fs.ReadByte()
            return ($b0 -eq 0x4D -and $b1 -eq 0x5A) # 'MZ'
        } finally {
            $fs.Dispose()
        }
    } catch {
        return $false
    }
}

function Find-SunshineExecutable {
    $cmd = Get-Command sunshine.exe -ErrorAction SilentlyContinue
    if ($cmd -and $cmd.Source -and (Test-Path -LiteralPath $cmd.Source -PathType Leaf)) {
        return $cmd.Source
    }
    $paths = @(
        "C:\Program Files\Sunshine\sunshine.exe",
        "C:\Program Files (x86)\Sunshine\sunshine.exe"
    )
    if ($env:LOCALAPPDATA) {
        $paths += (Join-Path $env:LOCALAPPDATA "Programs\Sunshine\sunshine.exe")
    }
    foreach ($p in $paths) {
        if (Test-Path -LiteralPath $p -PathType Leaf) {
            return $p
        }
    }
    return $null
}

function Find-TailscaleExecutable {
    $cmd = Get-Command tailscale.exe -ErrorAction SilentlyContinue
    if ($cmd -and $cmd.Source -and (Test-Path -LiteralPath $cmd.Source -PathType Leaf)) {
        return $cmd.Source
    }
    $paths = @(
        "C:\Program Files\Tailscale\tailscale.exe",
        "C:\Program Files (x86)\Tailscale\tailscale.exe"
    )
    foreach ($p in $paths) {
        if (Test-Path -LiteralPath $p -PathType Leaf) {
            return $p
        }
    }
    return $null
}

function Invoke-WingetInstallOrUpgrade([string]$PackageId, [bool]$AlreadyInstalled, [string]$WingetExe) {
    $verb = if ($AlreadyInstalled) { "upgrade" } else { "install" }
    Write-CompanionLog "Running winget $verb for $PackageId..."
    $wingetArgs = @(
        $verb,
        "--id", $PackageId,
        "--exact",
        "--source", "winget",
        "--accept-package-agreements",
        "--accept-source-agreements",
        "--silent",
        "--disable-interactivity"
    )
    $proc = Start-Process -FilePath $WingetExe -ArgumentList $wingetArgs -Wait -PassThru -NoNewWindow
    $code = $proc.ExitCode
    # 0 = success; -1978335189 (0x8A15002B) = already installed / no applicable update found
    if ($code -eq 0 -or $code -eq -1978335189) {
        Write-CompanionLog "winget $verb $PackageId finished with code $code (OK / up-to-date)."
        return $true
    }
    Write-CompanionLog "winget $verb $PackageId exited with code $code."
    return $false
}

function Install-OrUpdateSunshine {
    $existing = Find-SunshineExecutable
    $winget = Find-WingetPath
    if ($winget) {
        try {
            if (Invoke-WingetInstallOrUpgrade -PackageId "LizardByte.Sunshine" -AlreadyInstalled ($null -ne $existing) -WingetExe $winget) {
                return "OK (winget)"
            }
        } catch {
            Write-CompanionLog ("winget Sunshine failed: " + $_.Exception.Message)
        }
    } else {
        Write-CompanionLog "winget not available; using official GitHub release fallback for Sunshine."
    }

    $allowedHosts = @("github.com", "objects.githubusercontent.com", "release-assets.githubusercontent.com")
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/LizardByte/Sunshine/releases/latest" -Headers @{ "User-Agent" = "LuarPlay-Setup/1.0" } -TimeoutSec 30
    $asset = $release.assets | Where-Object {
        $_.name -match '^sunshine-windows-installer\.exe$' -or
        $_.name -match '^Sunshine-Windows-AMD64-installer\.exe$' -or
        $_.name -match 'sunshine.*windows.*installer.*\.exe$'
    } | Select-Object -First 1

    if (-not $asset -or [string]::IsNullOrWhiteSpace($asset.browser_download_url)) {
        throw "Could not find an official Sunshine Windows installer in the latest GitHub release."
    }
    $url = [string]$asset.browser_download_url
    if (-not (Test-AllowedHttpsUrl -Url $url -AllowedHosts $allowedHosts)) {
        throw "Rejected unexpected Sunshine download URL: $url"
    }

    $tempExe = Join-Path ([System.IO.Path]::GetTempPath()) ("sunshine-latest-" + [guid]::NewGuid().ToString("N") + ".exe")
    try {
        Write-CompanionLog ("Downloading latest Sunshine " + $release.tag_name + " (" + $asset.name + ")...")
        Invoke-WebRequest -Uri $url -OutFile $tempExe -UseBasicParsing -TimeoutSec 180
        if (-not (Test-PeHeader -FilePath $tempExe)) {
            throw "Downloaded Sunshine installer failed PE header verification."
        }
        $sig = Get-AuthenticodeSignature -FilePath $tempExe
        if ($sig.Status -eq "HashMismatch" -or $sig.Status -eq "NotTrusted") {
            throw ("Downloaded Sunshine installer failed Authenticode check: " + $sig.Status)
        }
        Write-CompanionLog ("Running Sunshine installer silently (signature status: " + $sig.Status + ")...")
        $proc = Start-Process -FilePath $tempExe -ArgumentList "/S" -Wait -PassThru
        if ($proc.ExitCode -ne 0) {
            throw ("Sunshine installer exited with code " + $proc.ExitCode)
        }
        return ("OK (GitHub " + $release.tag_name + ")")
    } finally {
        Remove-Item -LiteralPath $tempExe -Force -ErrorAction SilentlyContinue
    }
}

function Install-OrUpdateTailscale {
    $existing = Find-TailscaleExecutable
    $winget = Find-WingetPath
    if ($winget) {
        try {
            if (Invoke-WingetInstallOrUpgrade -PackageId "Tailscale.Tailscale" -AlreadyInstalled ($null -ne $existing) -WingetExe $winget) {
                return "OK (winget)"
            }
        } catch {
            Write-CompanionLog ("winget Tailscale failed: " + $_.Exception.Message)
        }
    } else {
        Write-CompanionLog "winget not available; using official pkgs.tailscale.com fallback."
    }

    $meta = Invoke-RestMethod -Uri "https://pkgs.tailscale.com/stable/?mode=json" -TimeoutSec 30
    $arch = $env:PROCESSOR_ARCHITECTURE
    $msiFile = if ($arch -eq "ARM64") { $meta.MSIs.arm64 } else { $meta.MSIs.amd64 }
    if ([string]::IsNullOrWhiteSpace($msiFile)) {
        throw "Could not resolve official Tailscale MSI for architecture $arch."
    }
    $url = "https://pkgs.tailscale.com/stable/" + $msiFile.TrimStart('/')
    if (-not (Test-AllowedHttpsUrl -Url $url -AllowedHosts @("pkgs.tailscale.com"))) {
        throw "Rejected unexpected Tailscale download URL: $url"
    }

    $tempMsi = Join-Path ([System.IO.Path]::GetTempPath()) ("tailscale-latest-" + [guid]::NewGuid().ToString("N") + ".msi")
    try {
        Write-CompanionLog ("Downloading latest Tailscale " + $meta.Version + " (" + $msiFile + ")...")
        Invoke-WebRequest -Uri $url -OutFile $tempMsi -UseBasicParsing -TimeoutSec 180
        $sig = Get-AuthenticodeSignature -FilePath $tempMsi
        $signer = if ($sig.SignerCertificate) { [string]$sig.SignerCertificate.Subject } else { "" }
        if ($sig.Status -ne "Valid" -or $signer -notmatch "Tailscale") {
            throw ("Tailscale MSI signature verification failed (Status=" + $sig.Status + ", Signer=" + $signer + ")")
        }
        Write-CompanionLog ("Installing Tailscale MSI silently (Version=" + $meta.Version + ")...")
        $proc = Start-Process -FilePath "msiexec.exe" -ArgumentList @("/i", ('"' + $tempMsi + '"'), "/passive", "/norestart") -Wait -PassThru
        if ($proc.ExitCode -ne 0 -and $proc.ExitCode -ne 3010) {
            throw ("Tailscale MSI exited with code " + $proc.ExitCode)
        }
        return ("OK (Tailscale " + $meta.Version + ")")
    } finally {
        Remove-Item -LiteralPath $tempMsi -Force -ErrorAction SilentlyContinue
    }
}

function Get-RecommendedSunshineEncoder {
    try {
        $gpus = Get-CimInstance -ClassName Win32_VideoController -ErrorAction Stop
        $names = ($gpus | ForEach-Object { [string]$_.Name }) -join " | "
        Write-CompanionLog ("Detected GPUs: " + $names)
        if ($names -match "NVIDIA") { return "nvenc" }
        if ($names -match "AMD|Radeon") { return "amdvce" }
        if ($names -match "Intel") { return "quicksync" }
    } catch {
        Write-CompanionLog ("GPU detection unavailable: " + $_.Exception.Message)
    }
    return ""
}

function Invoke-SunshineAutoConfig {
    $confCandidates = @(
        "C:\Program Files\Sunshine\config\sunshine.conf",
        "C:\Program Files (x86)\Sunshine\config\sunshine.conf"
    )
    if ($env:LOCALAPPDATA) {
        $confCandidates += (Join-Path $env:LOCALAPPDATA "Programs\Sunshine\config\sunshine.conf")
    }

    $confPath = $null
    foreach ($c in $confCandidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) {
            $confPath = $c
            break
        }
    }
    if (-not $confPath) {
        $sunExe = Find-SunshineExecutable
        if ($sunExe) {
            $dir = Join-Path (Split-Path -Parent $sunExe) "config"
            New-Item -ItemType Directory -Path $dir -Force | Out-Null
            $confPath = Join-Path $dir "sunshine.conf"
        }
    }

    if ($confPath) {
        $lines = @()
        if (Test-Path -LiteralPath $confPath -PathType Leaf) {
            $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
            $backupPath = "$confPath.bak-$stamp"
            Copy-Item -LiteralPath $confPath -Destination $backupPath -Force
            Write-CompanionLog ("Backed up sunshine.conf to " + $backupPath)
            $lines = @(Get-Content -LiteralPath $confPath -Encoding UTF8)
        }

        $encoder = Get-RecommendedSunshineEncoder
        $defaults = [ordered]@{
            "sunshine_name" = [string]$env:COMPUTERNAME
            "origin_web_ui_allowed" = "pc"
            "upnp" = "disabled"
        }
        if (-not [string]::IsNullOrWhiteSpace($encoder)) {
            $defaults["encoder"] = $encoder
        }

        $changed = $false
        foreach ($key in $defaults.Keys) {
            $pattern = '^\s*' + [regex]::Escape($key) + '\s*='
            $exists = $false
            foreach ($line in $lines) {
                if ($line -match $pattern) {
                    $exists = $true
                    break
                }
            }
            if (-not $exists) {
                $lines += ($key + " = " + $defaults[$key])
                $changed = $true
                Write-CompanionLog ("Set default sunshine.conf key: " + $key + " = " + $defaults[$key])
            }
        }

        if ($changed -or -not (Test-Path -LiteralPath $confPath -PathType Leaf)) {
            Set-Content -LiteralPath $confPath -Value $lines -Encoding UTF8
            Write-CompanionLog ("Saved sunshine.conf: " + $confPath)
        } else {
            Write-CompanionLog "sunshine.conf already configured; existing values preserved."
        }
    } else {
        Write-CompanionLog "Sunshine not found; skipping sunshine.conf update."
    }

    # Apply hardened Windows Firewall rules (private profile; admin ports LAN/Tailscale/IPv6 local only).
    try {
        & netsh.exe advfirewall firewall delete rule name="Luar Play Host TCP" *> $null
        & netsh.exe advfirewall firewall delete rule name="Luar Play Host Admin TCP" *> $null
        & netsh.exe advfirewall firewall delete rule name="Luar Play Host UDP" *> $null
        & netsh.exe advfirewall firewall delete rule name="Luar Play IDE Companion TCP" *> $null
        & netsh.exe advfirewall firewall add rule name="Luar Play Host TCP" dir=in action=allow protocol=TCP localport=47984,47989,48010 profile=private | Out-Null
        & netsh.exe advfirewall firewall add rule name="Luar Play Host Admin TCP" dir=in action=allow protocol=TCP localport=47990,47995 profile=private remoteip=localsubnet,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,100.64.0.0/10,fe80::/10,fc00::/7 | Out-Null
        & netsh.exe advfirewall firewall add rule name="Luar Play Host UDP" dir=in action=allow protocol=UDP localport=47998-48000 profile=private | Out-Null
        & netsh.exe advfirewall firewall add rule name="Luar Play IDE Companion TCP" dir=in action=allow protocol=TCP localport=47996 profile=private remoteip=localsubnet,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,100.64.0.0/10,fe80::/10,fc00::/7 | Out-Null
        Write-CompanionLog "Applied private Windows Firewall rules for Luar Play / Sunshine / IDE Companion."
    } catch {
        Write-CompanionLog ("Firewall rule setup warning: " + $_.Exception.Message)
    }

    try {
        $svc = Get-Service -Name "SunshineService" -ErrorAction SilentlyContinue
        if ($svc -and $svc.Status -ne "Running") {
            Start-Service -Name "SunshineService" -ErrorAction Stop
            Write-CompanionLog "Started SunshineService."
        }
    } catch {
        Write-CompanionLog ("Could not start SunshineService: " + $_.Exception.Message)
    }

    return "OK"
}

$summary = @()

if ($InstallSunshine) {
    try {
        $res = Install-OrUpdateSunshine
        $summary += "Sunshine: $res"
    } catch {
        $msg = $_.Exception.Message
        Write-CompanionLog ("ERROR Sunshine: " + $msg)
        $summary += "Sunshine: ERROR ($msg)"
    }
}

if ($AutoConfigSunshine) {
    try {
        $res = Invoke-SunshineAutoConfig
        $summary += "AutoConfig: $res"
    } catch {
        $msg = $_.Exception.Message
        Write-CompanionLog ("ERROR AutoConfig: " + $msg)
        $summary += "AutoConfig: ERROR ($msg)"
    }
}

if ($InstallTailscale) {
    try {
        $res = Install-OrUpdateTailscale
        $summary += "Tailscale: $res"
    } catch {
        $msg = $_.Exception.Message
        Write-CompanionLog ("ERROR Tailscale: " + $msg)
        $summary += "Tailscale: ERROR ($msg)"
    }
}

if ($summary.Count -eq 0) {
    Write-CompanionLog "No companion action selected."
} else {
    Write-CompanionLog ("SUMMARY: " + ($summary -join " | "))
}
exit 0
