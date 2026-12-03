$ErrorActionPreference = 'Stop'
$fixture = Join-Path $env:TEMP ('audacious-rpc-test-' + [guid]::NewGuid().ToString('N'))
$source = Join-Path $fixture 'input.dll'
$pluginDir = Join-Path $fixture 'plugins'
New-Item -ItemType Directory -Path $fixture | Out-Null
try {
    Set-Content -LiteralPath $source -Value 'fixture-plugin'
    Push-Location -LiteralPath $fixture
    try {
        & "$PSScriptRoot\..\tools\install.ps1" -PluginPath '.\input.dll' -PluginDir '.\plugins'
    } finally {
        Pop-Location
    }
    $destination = Join-Path $pluginDir 'discord-rpc.dll'
    if ((Get-Content -LiteralPath $destination -Raw).Trim() -ne 'fixture-plugin') { throw 'Installed contents differ.' }

    $overwriteBlocked = $false
    try { & "$PSScriptRoot\..\tools\install.ps1" -PluginPath $source -PluginDir $pluginDir } catch { $overwriteBlocked = $true }
    if (-not $overwriteBlocked) { throw 'Existing plugin overwrite was not blocked.' }

    & "$PSScriptRoot\..\tools\install.ps1" -PluginPath $source -PluginDir $pluginDir -Force
    if ((Get-ChildItem -LiteralPath $pluginDir -Filter 'discord-rpc.dll.backup.*').Count -ne 1) { throw 'Expected one backup.' }

    & "$PSScriptRoot\..\tools\install.ps1" -Uninstall -PluginDir $pluginDir
    if (Test-Path -LiteralPath $destination) { throw 'Uninstall did not remove plugin.' }
    & "$PSScriptRoot\..\tools\install.ps1" -Uninstall -PluginDir $pluginDir
} finally {
    Remove-Item -LiteralPath $fixture -Recurse -Force
}
Write-Output 'Windows installer fixture checks passed.'
