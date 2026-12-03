[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $PluginPath,

    [string] $AudaciousArchive
)

$ErrorActionPreference = 'Stop'
$plugin = (Resolve-Path -LiteralPath $PluginPath).ProviderPath
$temp = (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName.TrimEnd('\', '/')
$fixture = Join-Path $temp ('audacious-rpc-smoke-' + [guid]::NewGuid().ToString('N'))
$archiveHash = '483340144C0CC219E3811167BB3B55AF81EF666D8BC3041E922DF992354A9890'

function New-SilentWav([string] $Path) {
    $sampleRate = 44100
    $channels = 2
    $sampleBytes = 2
    $dataSize = $sampleRate * $channels * $sampleBytes
    $audio = [IO.BinaryWriter]::new([IO.File]::Create($Path))
    try {
        $ascii = [Text.Encoding]::ASCII
        $audio.Write($ascii.GetBytes('RIFF'))
        $audio.Write([int](36 + $dataSize))
        $audio.Write($ascii.GetBytes('WAVEfmt '))
        $audio.Write([int]16)
        $audio.Write([int16]1)
        $audio.Write([int16]$channels)
        $audio.Write([int]$sampleRate)
        $audio.Write([int]$dataSize)
        $audio.Write([int16]($channels * $sampleBytes))
        $audio.Write([int16]($sampleBytes * 8))
        $audio.Write($ascii.GetBytes('data'))
        $audio.Write([int]$dataSize)
        $audio.Write([byte[]]::new($dataSize))
    } finally {
        $audio.Dispose()
    }
}

New-Item -ItemType Directory -Path $fixture | Out-Null
try {
    if (-not $AudaciousArchive) {
        $AudaciousArchive = Join-Path $fixture 'audacious.zip'
        Invoke-WebRequest -UseBasicParsing -Uri 'https://distfiles.audacious-media-player.org/audacious-4.6.2-win32.zip' -OutFile $AudaciousArchive
    }
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $AudaciousArchive).Hash -ne $archiveHash) {
        throw 'Audacious 4.6.2 portable archive has an unexpected SHA-256 hash.'
    }

    $player = Join-Path $fixture 'player'
    $configRoot = Join-Path $fixture 'config'
    $instance = 9
    $profile = Join-Path $configRoot "audacious-$instance"
    $input = Join-Path $fixture 'fixture.wav'
    $output = Join-Path $fixture 'output'
    New-Item -ItemType Directory -Path $player, $profile, $output | Out-Null
    & tar.exe -xf $AudaciousArchive -C $player
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not extract the Audacious portable archive.'
    }
    $plugins = Join-Path $player 'lib/audacious'
    $general = Join-Path $plugins 'General'
    & "$PSScriptRoot/../tools/install.ps1" -PluginPath $plugin -PluginDir $general
    New-SilentWav $input

    # An older timestamp makes Audacious validate each entry against the DLL.
    # Selecting FileWriter lets playback run without a sound device on the runner.
    $registryPath = Join-Path $profile 'plugin-registry'
    $registry = @"
format 11
output $(Join-Path $plugins 'Output/filewriter.dll')
stamp 0
enabled 1
general $(Join-Path $general 'discord-rpc.dll')
stamp 0
enabled 1
"@
    Set-Content -LiteralPath $registryPath -Encoding ascii -Value $registry
    $outputUri = [uri]::new("$output/")
    Set-Content -LiteralPath (Join-Path $profile 'config') -Encoding ascii -Value @"
[filewriter]
file_path=$($outputUri.AbsoluteUri)
filenamefromtags=FALSE
save_original=FALSE
"@

    $bin = Join-Path $player 'bin'
    $processInfo = [Diagnostics.ProcessStartInfo]::new((Join-Path $bin 'audacious.exe'))
    $processInfo.WorkingDirectory = $bin
    $processInfo.UseShellExecute = $false
    $processInfo.CreateNoWindow = $true
    $processInfo.RedirectStandardError = $true
    $processInfo.Arguments = "-$instance -HqV `"$input`""
    # Use DLLs shipped with Audacious and Windows, as on an end user's system.
    $processInfo.EnvironmentVariables['PATH'] = "$bin;$env:SystemRoot\System32;$env:SystemRoot"
    $processInfo.EnvironmentVariables['XDG_CONFIG_HOME'] = $configRoot
    $processInfo.EnvironmentVariables['XDG_DATA_HOME'] = Join-Path $fixture 'data'
    $processInfo.EnvironmentVariables['XDG_CACHE_HOME'] = Join-Path $fixture 'cache'
    $process = [Diagnostics.Process]::Start($processInfo)
    try {
        $readLog = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(30000)) {
            $process.Kill()
            $process.WaitForExit()
            throw 'Audacious playback smoke test timed out.'
        }
        $log = $readLog.GetAwaiter().GetResult()
        if ($process.ExitCode -ne 0 -or
            $log -notmatch 'Starting Discord RPC\.' -or
            $log -notmatch 'Shutting down Discord RPC\.') {
            Write-Output $log
            throw "Audacious did not start and stop Discord RPC cleanly (exit $($process.ExitCode))."
        }
        $written = Get-ChildItem -LiteralPath $output -File
        if (-not ($written | Where-Object Length -GT 1000)) {
            Write-Output $log
            throw 'Audacious FileWriter did not produce audio from the playback fixture.'
        }
    } finally {
        $process.Dispose()
    }
    Write-Output 'Audacious 4.6.2 loaded Discord RPC and played a WAV on Windows.'
} finally {
    $resolved = Get-Item -LiteralPath $fixture
    if ($resolved.Parent.FullName.TrimEnd('\', '/') -ne $temp -or
        ($resolved.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected fixture directory: $fixture"
    }
    # The upstream D-Bus helper can briefly retain a lock after playback ends.
    for ($attempt = 0; $attempt -lt 10; $attempt++) {
        try {
            Remove-Item -LiteralPath $resolved.FullName -Recurse -Force
            break
        } catch {
            if ($attempt -eq 9) { throw }
            Start-Sleep -Milliseconds 500
        }
    }
}
