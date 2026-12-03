[CmdletBinding()]
param(
    [string] $PluginPath,
    [string] $PluginDir,
    [switch] $Uninstall,
    [switch] $Force
)

$ErrorActionPreference = 'Stop'
$pluginName = 'discord-rpc.dll'

if (-not $PluginDir) {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} 'Audacious\lib\audacious\General'),
        (Join-Path $env:ProgramFiles 'Audacious\lib\audacious\General'),
        (Join-Path $env:LOCALAPPDATA 'Programs\Audacious\lib\audacious\General')
    ) | Where-Object { $_ -and (Test-Path (Split-Path (Split-Path (Split-Path $_ -Parent) -Parent) -Parent)) }
    if (-not $candidates) {
        throw 'Audacious plugin directory not found. Pass -PluginDir explicitly.'
    }
    $PluginDir = $candidates[0]
}

$PluginDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PluginDir)
$destination = Join-Path $PluginDir $pluginName

if ($Uninstall) {
    if (Test-Path -LiteralPath $destination) {
        Remove-Item -LiteralPath $destination -Force
        Write-Output "Removed $destination"
    } else {
        Write-Output "Already absent: $destination"
    }
    exit 0
}

if (-not $PluginPath) {
    $PluginPath = Join-Path $PSScriptRoot $pluginName
}
$PluginPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PluginPath)
if (-not (Test-Path -LiteralPath $PluginPath -PathType Leaf)) {
    throw "Plugin file not found: $PluginPath. Pass -PluginPath to select a different file."
}

New-Item -ItemType Directory -Path $PluginDir -Force | Out-Null
if (Test-Path -LiteralPath $destination) {
    if (-not $Force) {
        throw "Refusing to overwrite $destination. Pass -Force to create a backup first."
    }
    $stamp = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ')
    $backup = "$destination.backup.$stamp"
    Copy-Item -LiteralPath $destination -Destination $backup
    Write-Output "Backed up existing plugin to $backup"
}

$temporary = Join-Path $PluginDir ('.discord-rpc.dll.' + [guid]::NewGuid().ToString('N') + '.tmp')
try {
    Copy-Item -LiteralPath $PluginPath -Destination $temporary
    Move-Item -LiteralPath $temporary -Destination $destination -Force
} finally {
    if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
}
Write-Output "Installed $destination"
