[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $ArchivePath
)

$ErrorActionPreference = 'Stop'
if ((Get-ExecutionPolicy) -ne 'RemoteSigned') {
    throw 'Run this fixture in a Windows PowerShell process with RemoteSigned.'
}

$tempRoot = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).ProviderPath.TrimEnd('\')
$fixture = Join-Path $tempRoot ('audacious-rpc-download-' + [guid]::NewGuid().ToString('N'))
$package = Join-Path $fixture 'package'
$pluginDir = Join-Path $fixture 'Audacious/lib/audacious/General'
$destination = Join-Path $pluginDir 'discord-rpc.dll'
New-Item -ItemType Directory -Path $fixture | Out-Null
try {
    Expand-Archive -LiteralPath $ArchivePath -DestinationPath $package
    $installer = Join-Path $package 'install.ps1'
    $binary = Join-Path $package 'discord-rpc.dll'
    $expectedHash = (Get-FileHash -LiteralPath $binary).Hash

    # Simulate the Internet zone marker added by browsers and ZIP extraction.
    Set-Content -LiteralPath $installer -Stream Zone.Identifier -Value '[ZoneTransfer]', 'ZoneId=3'
    $wasBlocked = $false
    try {
        & $installer -PluginDir $pluginDir
    } catch [System.Management.Automation.PSSecurityException] {
        $wasBlocked = $true
    }
    if (-not $wasBlocked -or (Test-Path -LiteralPath $pluginDir)) {
        throw 'Expected RemoteSigned to block the marked script before installation.'
    }

    # Exercise the manual install option while the script is still blocked.
    New-Item -ItemType Directory -Path $pluginDir -Force | Out-Null
    Copy-Item -LiteralPath $binary -Destination $pluginDir
    if ((Get-FileHash -LiteralPath $destination).Hash -ne $expectedHash) {
        throw 'The manually installed DLL differs from the packaged DLL.'
    }
    Remove-Item -LiteralPath $destination

    Unblock-File -LiteralPath $installer
    # Run outside the archive directory to verify the default uses the script location.
    & $installer -PluginDir $pluginDir
    if ((Get-FileHash -LiteralPath $destination).Hash -ne $expectedHash) {
        throw 'The installer did not copy the packaged DLL.'
    }
    if ((Get-ExecutionPolicy) -ne 'RemoteSigned') {
        throw 'The install changed the effective execution policy.'
    }
} finally {
    $resolved = Get-Item -LiteralPath $fixture
    if ($resolved.Parent.FullName -ne $tempRoot -or
        ($resolved.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected fixture directory: $fixture"
    }
    Remove-Item -LiteralPath $resolved.FullName -Recurse -Force
}
Write-Output 'Downloaded Windows package passed RemoteSigned and manual install checks.'
