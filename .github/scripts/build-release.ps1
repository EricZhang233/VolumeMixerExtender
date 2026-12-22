param(
    [Parameter(Mandatory)][string]$Tag,
    [ValidateSet('vs17-x64', 'vs18-x64')][string]$Preset = 'vs18-x64',
    [string]$PackageDirectory
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Tag -cnotmatch '^v\d+\.\d+\.\d+(\.\d+)?$') { throw 'Invalid release tag.' }
$versionHeader = Get-Content "$PSScriptRoot/../../Version.h" -Raw
if ($versionHeader -notmatch 'VMEX_VERSION_STRING\s+"([0-9.]+)"') { throw 'Missing version source.' }
$version = $Matches[1]
if ($Tag -cne "v$version") { throw 'Tag does not match Version.h.' }
if (-not $PackageDirectory) {
    $PackageDirectory = Join-Path ([IO.Path]::GetTempPath()) ('VMEX.Release.' + [guid]::NewGuid().ToString('N'))
}
$packageRoot = [IO.Path]::GetFullPath($PackageDirectory)
if ((Test-Path -LiteralPath $packageRoot) -and (Get-ChildItem -LiteralPath $packageRoot -Force | Select-Object -First 1)) {
    throw 'Release package directory must be empty.'
}
$setupName = "VolumeMixerExtender_Setup_$version.exe"
$setupPath = Join-Path $packageRoot $setupName
$scratch = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { Join-Path $PSScriptRoot '../../../.temp/VolumeMixerExtender' }
$scratch = [IO.Directory]::CreateDirectory($scratch).FullName
$workspace = [IO.Directory]::CreateDirectory((Join-Path $scratch ('esi-' + [guid]::NewGuid().ToString('N'))))
$previousTemp = $env:TEMP
$previousTmp = $env:TMP
try {
    $env:TEMP = $env:TMP = $workspace.FullName
    $payloadDirectory = Join-Path $workspace.FullName 'payload'
    cmake --preset $Preset -DBUILD_TESTING=OFF -DVMEX_BUILD_RECORDING_DRIVER=ON "-DVMEX_SETUP_PAYLOAD_DIR=$payloadDirectory"
    cmake --build "obj/$Preset" --config Release --clean-first --target vmex_setup_payload

    $expected = @('vmex.exe', 'vmex_core.dll', 'vmex_manager.exe',
        'vmex_tap.dll', 'vmex_launcher.dll', 'xamldiagnostics.dll')
    foreach ($entry in Get-ChildItem -LiteralPath $payloadDirectory -Force) {
        if ($entry.PSIsContainer -or $entry.Name -cnotin $expected) { throw "Unexpected payload member $($entry.Name)." }
    }
    foreach ($name in $expected) {
        $entry = Get-Item -LiteralPath (Join-Path $payloadDirectory $name)
        if ($entry.Length -eq 0) { throw "Empty payload member $name." }
        if ($name -cne 'xamldiagnostics.dll' -and ($entry.VersionInfo.ProductVersion -cne $version -or
            $entry.VersionInfo.CompanyName -cne 'EricSoft')) {
            throw "Product version or company mismatch in $name."
        }
        $memberHash = (Get-FileHash -LiteralPath $entry.FullName -Algorithm SHA256).Hash
        $builtHash = (Get-FileHash -LiteralPath "bin/Release/$name" -Algorithm SHA256).Hash
        if ($memberHash -cne $builtHash) { throw "Payload differs from fresh build: $name." }
    }
    & "$PSScriptRoot/../../Test/DiagnosticsPackageTests.ps1" -Path 'bin/Release/xamldiagnostics.dll'
    & "$PSScriptRoot/../../Test/DriverPackageTests.ps1" -Path 'bin/Release/vmex_core.dll'

    Copy-Item -LiteralPath 'installer/installer.yaml', 'ico.ico' -Destination $workspace.FullName
    & "$PSScriptRoot/../../installer/installer.ps1" -Config (Join-Path $workspace.FullName 'installer.yaml') `
        -PayloadPath $payloadDirectory -DestinationPath $setupPath | Out-Host
    if ((Get-Item -LiteralPath $setupPath).VersionInfo.ProductVersion -cne $version) { throw 'ESI package version mismatch.' }
} finally {
    $env:TEMP = $previousTemp
    $env:TMP = $previousTmp
    $workspace.Refresh()
    if ($workspace.Exists -and $workspace.Parent.FullName -eq $scratch -and
        !($workspace.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $workspace.FullName -Recurse -Force
    }
}
Write-Output "Built $setupName SHA256=$((Get-FileHash -LiteralPath $setupPath -Algorithm SHA256).Hash)"
if ($env:GITHUB_OUTPUT) {
    @("version=$version", "setup_path=$setupPath", "artifact_name=vmex-release-$version", "setup_name=$setupName") |
        Out-File -LiteralPath $env:GITHUB_OUTPUT -Encoding utf8 -Append
}
