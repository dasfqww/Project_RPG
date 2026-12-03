[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$RuntimeProject,
    [string]$EngineRoot = 'D:/UE_5.8',
    [ValidateRange(1024,65535)][int]$Port = 17891,
    [string]$OutputRoot,
    [switch]$Visible,
    [ValidateRange(0,300)][int]$LagMs = 0,
    [ValidateRange(0,20)][int]$Loss = 0,
    [string]$AssetCache,
    [ValidateRange(30,300)][int]$TimeoutSeconds = 240,
    [switch]$CastFeedback
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'GuardianMelee2Artifacts.ps1')
$runtime = [IO.Path]::GetFullPath($RuntimeProject)
$project = Join-Path $runtime 'Project_RPG.uproject'
$module = Join-Path $runtime 'Binaries/Win64/UnrealEditor-Project_RPG.dll'
if (!(Test-Path -LiteralPath $project) -or !(Test-Path -LiteralPath $module)) {
    throw 'Supply an already-built, coordinated runtime project; this runner never builds or modifies it.'
}
$hash = (Get-FileHash -LiteralPath $module).Hash
if (!$OutputRoot) { $OutputRoot = Join-Path $PSScriptRoot '../../Saved/BuildChecks/JustGuardNetwork' }
$root = [IO.Path]::GetFullPath($OutputRoot)
$run = Join-Path $root ([Guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $run
$temp = Join-Path $run 'Temp'
$null = New-Item -ItemType Directory -Path $temp
$processes = @{}
$proof = [ordered]@{passed=$false;moduleSHA256=$hash;runtimeProject=$runtime;port=$Port;outgoingLagMs=$LagMs;loss=$Loss;roles=@();failure=$null;cleanup=$null}
$old = $env:UE_SKIP_UBT_SDK_SETUP
$env:UE_SKIP_UBT_SDK_SETUP = '1'
function Save-Proof {
    $proof | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 (Join-Path $run 'Result.json')
}
function Start-Role([string]$role) {
    $exe = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
    $cmd = 't.MaxFPS 30'
    $args = @('-unattended','-nop4','-nosplash','-nosteam','-DisablePython','-NoLiveCoding','-NoLoadingScreen',
        '-RPGNetTestMode','-RPGRequireIris','-UseIrisReplication=1','-NoAssetRegistryCacheWrite','-DDC-ForceMemoryCache',
        '-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=Null','-LogCmds="LogRPGJustGuard Verbose"')
    $args += @("-PktLagMin=$LagMs","-PktLagMax=$LagMs","-PktLoss=$Loss")
    if ($CastFeedback) { $args += '-RPGJustGuardCastProof' }
    if ($AssetCache) { $args += ('-AssetRegistryCacheRootFolder="'+$AssetCache+'"') }
    if ($role -eq 'server') {
        $destination = '/Engine/Maps/Entry?game=/Script/Engine.GameModeBase'
        $args += @('-server',"-port=$Port",'-nullrhi','-nosound')
    } else {
        $destination = '/Engine/Maps/Entry'
        $args += '-game'
        $cmd += ",open 127.0.0.1:$Port"
        if ($role -eq 'owner') { $args += '-RPGJustGuardOwner' }
        if ($role -eq 'owner' -and $Visible) {
            $exe = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe'
            $args += @('-RPGJustGuardCapture','-D3D11','-windowed','-ResX=1080','-ResY=720')
            if ($CastFeedback) { $args += '-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0' }
            $cmd = "t.MaxFPS 30,showflag.Lighting 0,open 127.0.0.1:$Port"
        } elseif ($CastFeedback) {
            $args += @('-D3D11','-RenderOffscreen','-ResX=640','-ResY=480','-AudioMixer')
        } else { $args += @('-nullrhi','-nosound') }
        if ($CastFeedback) {
            $cmd = 't.IdleWhenNotForeground 0,r.VSync 0,sg.ShadowQuality 0,sg.PostProcessQuality 0,' + $cmd
        }
    }
    $args = @(('"'+$project+'"'),$destination,'-RPGJustGuardNetworkProof',
        ('-RPGJustGuardProofDir="'+$run+'"'),('-UserDir="'+(Join-Path $temp $role)+'"'),
        ('-abslog="'+(Join-Path $run ($role+'.log'))+'"'),('-ExecCmds="'+$cmd+'"')) + $args
    @{file=$exe;arguments=$args} | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 (Join-Path $run ($role+'.command.json'))
    $style = if ($role -eq 'owner' -and $Visible) {'Normal'} else {'Hidden'}
    $proc = Start-Process -FilePath $exe -ArgumentList $args -WindowStyle $style -PassThru
    $null = $proc.Handle
    $processes[$role] = $proc
    Write-Host "$role PID=$($proc.Id) proof=$run"
}
function Wait-File([string]$name,[int]$seconds=$TimeoutSeconds) {
    $deadline = [DateTime]::UtcNow.AddSeconds($seconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        if (Test-Path -LiteralPath (Join-Path $run $name)) { return }
        foreach ($role in $processes.Keys) {
            if ($processes[$role].HasExited) { throw "$role exited $($processes[$role].ExitCode) before $name" }
        }
        Start-Sleep -Milliseconds 200
    }
    throw "Timed out waiting for $name"
}
function Test-GuardDelivery {
    $proof.phases = @([IO.File]::ReadAllText((Join-Path $run 'server.phase1')),[IO.File]::ReadAllText((Join-Path $run 'server.phase2')),[IO.File]::ReadAllText((Join-Path $run 'server.phase3')))
    # The actual network route must see redundant packets and accept each
    # unique defender/edge at most once, even under loss or reordering.
    $serverLog = Join-Path $run 'server.log'
    $accepted = @(Select-String -LiteralPath $serverLog -Pattern 'JustGuardAccepted Pawn=(\S+) Sequence=(\d+)')
    $duplicates = @(Select-String -LiteralPath $serverLog -SimpleMatch 'JustGuardDuplicate')
    $rejected = @(Select-String -LiteralPath $serverLog -SimpleMatch 'JustGuardRejected')
    $edges = @($accepted | ForEach-Object { $_.Matches[0].Groups[1].Value + ':' + $_.Matches[0].Groups[2].Value })
    if ($accepted.Count -lt 3 -or $accepted.Count -gt 4 -or !$duplicates.Count -or
        @($edges | Group-Object | Where-Object Count -gt 1).Count) {
        throw 'Redundant guard packets were not deduplicated as expected'
    }
    $proof.delivery = @{accepted=$accepted.Count;duplicateCopies=$duplicates.Count;rejectedEdges=$rejected.Count;acceptedIdentities=$edges}
}
function Test-CastFeedback {
    $pattern = 'JustGuardCastCue Caster=(\S+) Threat=(\S+) Serial=(\d+) FX=1 Audio=1'
    $proof.castCues = @{}
    foreach ($role in @('server','owner','observer')) {
        $lines = @(Select-String -LiteralPath (Join-Path $run "$role.log") -SimpleMatch 'JustGuardCastCue')
        if ($role -eq 'server') {
            if ($lines.Count) { throw 'Dedicated server played a cosmetic cast cue' }
            continue
        }
        if ($lines.Count -ne 4) { throw "$role expected four cast cues, found $($lines.Count)" }
        $melee = @()
        $flights = @()
        foreach ($line in $lines) {
            if ($line.Line -notmatch $pattern) { throw "$role missing cast effect or playing sound" }
            if ($Matches[1] -eq $Matches[2]) { $melee += $Matches[3] }
            else { $flights += $Matches[3] }
        }
        if (($melee -join ',') -ne '1,2' -or ($flights -join ',') -ne '1,2') {
            throw "$role cast serials did not match two attacks and two guardable launches"
        }
        $proof.castCues[$role] = @($lines | ForEach-Object Line)
    }
}

try {
    if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) { throw "UDP port $Port is in use" }
    Start-Role 'server'; Wait-File 'server.ready'
    Start-Role 'owner'; Wait-File 'first.ready'
    Start-Role 'observer'; Wait-File 'server.result'
    $server = [IO.File]::ReadAllText((Join-Path $run 'server.result'))
    if (!$server.StartsWith('PASS')) { throw $server }
    Wait-File 'owner.result' 30; Wait-File 'observer.result' 30
    foreach ($role in @('server','owner','observer')) {
        $value = [IO.File]::ReadAllText((Join-Path $run ($role+'.result')))
        if (!$value.StartsWith('PASS')) { throw "$role validation failed: $value" }
        # The probe's successful presentation must include the original guard montage.
        if (!$CastFeedback -and $role -ne 'server' -and !$value.Contains('poseSeen=1')) { throw "$role did not observe the guard montage" }
        $loaded = @(Get-Process -Id $processes[$role].Id -ErrorAction Stop |
            Select-Object -ExpandProperty Modules | Where-Object ModuleName -eq 'UnrealEditor-Project_RPG.dll')
        if ($loaded.Count -ne 1 -or [IO.Path]::GetFullPath($loaded[0].FileName) -ine [IO.Path]::GetFullPath($module)) {
            throw "$role loaded a different module"
        }
        $condition = "GUARD_LATENCY_NET Role=$role LagMin=$LagMs LagMax=$LagMs Loss=$Loss"
        if (!(Select-String -LiteralPath (Join-Path $run ($role+'.log')) -SimpleMatch $condition -Quiet)) { throw "$role did not report requested network emulation" }
        $proof.roles += @{role=$role;result=$value;loadedModule=$loaded[0].FileName}
    }
    if ($CastFeedback) { Test-CastFeedback } else { Test-GuardDelivery }
    if ($CastFeedback -and $Visible) { Wait-File 'CastMix.wav' 15 }
    if ((Get-FileHash -LiteralPath $module).Hash -ne $hash) { throw 'Runtime module changed during test' }
    $proof.passed = $true
} catch {
    $proof.failure = $_.Exception.Message
} finally {
    $null = New-Item -ItemType File -Force (Join-Path $run 'exit')
    $released=$true
    foreach ($proc in $processes.Values) {
        try {
            if (!$proc.HasExited -and !$proc.WaitForExit(5000)) { $proc.Kill() }
            if (!$proc.WaitForExit(15000)) { throw 'Owned process did not exit' }
        } catch { $released=$false; $proof.failure = [string]$proof.failure + '; ' + $_.Exception.Message }
    }
    if ($released) {
        try { $proof.cleanup = Remove-GuardianProbeArtifact $temp $run }
        catch { $proof.failure = [string]$proof.failure + '; Cleanup: ' + $_.Exception.Message }
    }
    if ($null -eq $old) { Remove-Item Env:UE_SKIP_UBT_SDK_SETUP -ErrorAction SilentlyContinue }
    else { $env:UE_SKIP_UBT_SDK_SETUP = $old }
    $proof.passed = $proof.passed -and !$proof.failure -and !(Test-Path -LiteralPath $temp)
    Save-Proof
}
if (!$proof.passed) { throw "JustGuard proof failed: $($proof.failure); $run" }
Write-Host "JustGuard proof passed: $run"
