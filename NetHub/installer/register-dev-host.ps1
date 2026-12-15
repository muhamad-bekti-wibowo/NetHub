param(
    [Parameter(Mandatory = $true)]
    [string]$ExtensionId,
    [ValidateSet("Chrome", "Edge", "Both")]
    [string]$Browser = "Chrome"
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$hostExe = Join-Path $scriptDir "..\out\x64\Release\NetHub.BrowserHost.exe"
$hostExe = (Resolve-Path $hostExe).Path

$dataDir = Join-Path $env:LOCALAPPDATA "NetHub"
New-Item -ItemType Directory -Path $dataDir -Force | Out-Null

$manifest = @{
    name            = "com.mbektiw.nethub"
    description     = "NetHub Multi-Segment Download Manager Native Messaging Host"
    path            = $hostExe
    type            = "stdio"
    allowed_origins = @("chrome-extension://$ExtensionId/")
} | ConvertTo-Json -Depth 4

$manifestPath = Join-Path $dataDir "com.mbektiw.nethub.dev.json"
[System.IO.File]::WriteAllText($manifestPath, $manifest, [System.Text.UTF8Encoding]::new($false))

if ($Browser -eq "Chrome" -or $Browser -eq "Both") {
    $chromeKey = "HKCU:\Software\Google\Chrome\NativeMessagingHosts\com.mbektiw.nethub"
    New-Item -Path $chromeKey -Force | Out-Null
    Set-ItemProperty -Path $chromeKey -Name "(Default)" -Value $manifestPath
    Write-Host "Registered Chrome native host -> $manifestPath"
}

if ($Browser -eq "Edge" -or $Browser -eq "Both") {
    $edgeKey = "HKCU:\Software\Microsoft\Edge\NativeMessagingHosts\com.mbektiw.nethub"
    New-Item -Path $edgeKey -Force | Out-Null
    Set-ItemProperty -Path $edgeKey -Name "(Default)" -Value $manifestPath
    Write-Host "Registered Edge native host -> $manifestPath"
}
