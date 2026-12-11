param(
    [Parameter(Mandatory = $true)]
    [string]$TargetDir,
    [string]$Version = "1.0.4370.26",
    [string]$ExpectedSha256 = "1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Test-SdkReady {
    param([string]$Dir, [string]$ReqVersion)
    $h1 = Join-Path $Dir "WebView2.h"
    $h2 = Join-Path $Dir "WebView2EnvironmentOptions.h"
    $lib = Join-Path $Dir "WebView2LoaderStatic.lib"
    $lic = Join-Path $Dir "LICENSE.txt"
    $verFile = Join-Path $Dir "sdk-version.txt"
    if (-not ((Test-Path $h1) -and (Test-Path $h2) -and (Test-Path $lib) -and (Test-Path $lic) -and (Test-Path $verFile))) {
        return $false
    }
    $actualVer = (Get-Content -LiteralPath $verFile -Raw).Trim()
    return $actualVer -eq $ReqVersion
}

try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    $resolvedTarget = [System.IO.Path]::GetFullPath($TargetDir)
    if (Test-SdkReady -Dir $resolvedTarget -ReqVersion $Version) {
        Write-Host ("WebView2 SDK {0} already ready at {1}" -f $Version, $resolvedTarget)
        exit 0
    }

    $parentDir = Split-Path -Parent $resolvedTarget
    if (-not (Test-Path $parentDir)) {
        New-Item -ItemType Directory -Path $parentDir -Force | Out-Null
    }

    $mutex = New-Object System.Threading.Mutex($false, "Local\FatFishPet.FetchWebView2Sdk")
    $hasHandle = $false
    try {
        try {
            $hasHandle = $mutex.WaitOne([TimeSpan]::FromMinutes(3))
        } catch [System.Threading.AbandonedMutexException] {
            $hasHandle = $true
        }
        if (-not $hasHandle) {
            throw "Timed out waiting for WebView2 SDK bootstrap mutex."
        }

        if (Test-SdkReady -Dir $resolvedTarget -ReqVersion $Version) {
            Write-Host ("WebView2 SDK {0} already ready at {1}" -f $Version, $resolvedTarget)
            exit 0
        }

        $verLower = $Version.ToLowerInvariant()
        $url = "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$verLower/microsoft.web.webview2.$verLower.nupkg"
        $stageDir = Join-Path $parentDir (".wv2-stage-" + $PID + "-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
        $zipPath = Join-Path $stageDir "webview2.zip"
        $extractDir = Join-Path $stageDir "unzipped"
        $assembledDir = Join-Path $stageDir "sdk"

        New-Item -ItemType Directory -Path $stageDir, $extractDir, $assembledDir -Force | Out-Null
        try {
            Write-Host ("Downloading Microsoft.Web.WebView2 {0} from NuGet..." -f $Version)
            $downloaded = $false
            for ($attempt = 1; $attempt -le 3; $attempt++) {
                try {
                    Invoke-WebRequest -Uri $url -OutFile $zipPath -UseBasicParsing -TimeoutSec 60
                    $downloaded = $true
                    break
                } catch {
                    if ($attempt -ge 3) { throw }
                    Start-Sleep -Seconds (2 * $attempt)
                }
            }
            if (-not $downloaded -or -not (Test-Path $zipPath)) {
                throw "Failed to download WebView2 NuGet package."
            }

            if (-not [string]::IsNullOrWhiteSpace($ExpectedSha256)) {
                $actualSha = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
                $expectedLower = $ExpectedSha256.Trim().ToLowerInvariant()
                if ($actualSha -ne $expectedLower) {
                    throw ("WebView2 NuGet SHA-256 mismatch: expected {0}, got {1}" -f $expectedLower, $actualSha)
                }
            }

            [System.IO.Compression.ZipFile]::ExtractToDirectory($zipPath, $extractDir)

            $srcInc = Join-Path $extractDir "build\native\include"
            $srcH1 = Join-Path $srcInc "WebView2.h"
            $srcH2 = Join-Path $srcInc "WebView2EnvironmentOptions.h"
            $srcLib = Join-Path $extractDir "build\native\x64\WebView2LoaderStatic.lib"
            $srcLic = Join-Path $extractDir "LICENSE.txt"
            foreach ($reqFile in @($srcH1, $srcH2, $srcLib, $srcLic)) {
                if (-not (Test-Path $reqFile)) {
                    throw ("Missing expected file in WebView2 package: {0}" -f $reqFile)
                }
            }

            Get-ChildItem -LiteralPath $srcInc | ForEach-Object {
                Copy-Item -LiteralPath $_.FullName -Destination $assembledDir -Recurse -Force
            }
            Copy-Item -LiteralPath $srcLib -Destination (Join-Path $assembledDir "WebView2LoaderStatic.lib") -Force
            Copy-Item -LiteralPath $srcLic -Destination (Join-Path $assembledDir "LICENSE.txt") -Force
            [System.IO.File]::WriteAllText((Join-Path $assembledDir "sdk-version.txt"), $Version + "`r`n", (New-Object System.Text.UTF8Encoding($false)))

            if (Test-Path $resolvedTarget) {
                Remove-Item -LiteralPath $resolvedTarget -Recurse -Force
            }
            Move-Item -LiteralPath $assembledDir -Destination $resolvedTarget -Force
            if (-not (Test-SdkReady -Dir $resolvedTarget -ReqVersion $Version)) {
                throw "WebView2 SDK assembly verification failed after staging."
            }
            Write-Host ("WebView2 SDK {0} ready at {1}" -f $Version, $resolvedTarget)
        } finally {
            if (Test-Path $stageDir) {
                Remove-Item -LiteralPath $stageDir -Recurse -Force -ErrorAction SilentlyContinue
            }
        }
    } finally {
        if ($hasHandle) {
            try { $mutex.ReleaseMutex() } catch {}
        }
        $mutex.Dispose()
    }
    exit 0
} catch {
    [Console]::Error.WriteLine("ERROR: " + $_.Exception.Message)
    exit 1
}
