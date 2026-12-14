[CmdletBinding()]
param([string]$EngineRoot = 'D:/UE_5.8', [switch]$IncludeSession, [switch]$IncludeActors, [switch]$IncludePresentation, [switch]$IncludeRiderPose, [switch]$IncludeDashPresentation, [switch]$IncludeWorld, [switch]$IncludeAbilities, [switch]$IncludeConsume, [switch]$IncludeDamage, [switch]$IncludeControl, [switch]$IncludeDashAdmission, [switch]$IncludeDashMotion, [switch]$IncludeDashGAS, [switch]$IncludeDashReplay, [switch]$IncludeDashGrant, [switch]$IncludeDashPrediction, [switch]$IncludeEmote, [switch]$IncludeInteraction, [switch]$IncludeLocalInteraction, [switch]$IncludeTimedInteraction, [switch]$IncludeSnapshot, [string]$SnapshotWireFixture="", [switch]$IncludeContentSettings, [ValidateRange(1,4)][int]$MaxParallelActions=1)
$ErrorActionPreference = 'Stop'
$workspace = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$id = [Guid]::NewGuid().ToString('N')
if ($IncludeRiderPose -or $IncludeDashPresentation) { $IncludePresentation = $true }
if ($IncludeEmote) { $IncludeDashPrediction = $true }
if ($IncludeInteraction) { $IncludeDashMotion = $true }
if ($IncludeDashPrediction) { $IncludeDashGrant = $true }
if ($IncludeDashGrant) { $IncludeDashReplay = $true }
if ($IncludeDashReplay) { $IncludeDashGAS = $true }
if ($IncludeDashGAS) { $IncludeDashMotion = $true }
if ($IncludeDashMotion) { $IncludeDashAdmission = $true }
if ($IncludeControl) { $IncludeDamage = $true }
if ($IncludeDashAdmission) { $IncludeActors = $true }
if ($IncludePresentation) { $IncludeActors = $true }
if ($IncludeWorld -or $IncludeAbilities -or $IncludeConsume -or $IncludeDamage) { $IncludeActors = $true }
if ($IncludeInteraction) { $IncludeActors = $true }
if ($IncludeLocalInteraction) { $IncludeActors = $true }
if ($IncludeTimedInteraction) { $IncludeActors = $true }
if ($IncludeSnapshot) { $IncludeActors = $true }
if ($IncludeContentSettings) { $IncludeActors = $true }
if ($IncludeActors) { $IncludeSession = $true }
$suite = if ($IncludeDashMotion) { 'RidingDashMotion' } elseif ($IncludeDashAdmission) { 'RidingDashAdmission' } elseif ($IncludeControl) { 'RidingControl' } elseif ($IncludeDamage) { 'RidingDamage' } elseif ($IncludeConsume) { 'RidingConsume' } elseif ($IncludeAbilities) { 'RidingAbilityGate' } elseif ($IncludeWorld) { 'RidingRegions' } elseif ($IncludePresentation) { 'RidingPresentation' } elseif ($IncludeActors) { 'RidingActors' } elseif ($IncludeSession) { 'RidingSession' } else { 'RidingFoundation' }
$reservation = if ($IncludeDashMotion) { 'riding-dash-motion-20261109' } elseif ($IncludeDashAdmission) { 'riding-dash-admission-20261109' } elseif ($IncludeControl) { 'riding-control-20261109' } elseif ($IncludeDamage) { 'riding-damage-20261109' } elseif ($IncludeConsume) { 'riding-consume-20261108' } elseif ($IncludeAbilities) { 'riding-ability-gate-20261108' } elseif ($IncludeWorld) { 'riding-regions-20261108' } elseif ($IncludePresentation) { 'riding-presentation-20261108' } elseif ($IncludeActors) { 'riding-actors-20261106' } elseif ($IncludeSession) { 'riding-session-20261106' } else { 'riding-foundation-20261106' }
$testFilter = if ($IncludeSession) { 'ProjectRPG.Riding' } else { 'ProjectRPG.Riding.Foundation' }
if ($IncludeDashGAS) { $suite = 'RidingDashGAS'; $reservation = 'riding-dash-gas-20261109' }
$proofDate = if ($IncludeDashAdmission) { '20261109' } elseif ($IncludeDamage) { '20261109' } elseif ($IncludePresentation -or $IncludeWorld -or $IncludeAbilities -or $IncludeConsume) { '20261108' } else { '20261106' }
if ($IncludeDashReplay) { $suite='RidingDashReplay'; $reservation='riding-dash-replay-20261110'; $proofDate='20261110' }
if ($IncludeDashGrant) { $suite='RidingDashGrant'; $reservation='riding-dash-grant-20261110'; $proofDate='20261110' }
if ($IncludeDashPrediction) { $suite='RidingDashPrediction'; $reservation='riding-dash-prediction-20261110'; $proofDate='20261110' }
if ($IncludeEmote) { $suite='RidingEmote'; $reservation='riding-emote-20261112'; $proofDate='20261112' }
if ($IncludeInteraction) { $suite='RidingInteraction'; $reservation='riding-interaction-20261112'; $proofDate='20261112' }
if ($IncludeLocalInteraction) { $suite='RidingLocalInteraction'; $reservation='riding-local-interaction-20261113'; $proofDate='20261113' }
if ($IncludeTimedInteraction) { $suite='RidingTimedInteraction'; $reservation='riding-timed-interaction-20261113'; $proofDate='20261113' }
if ($IncludeSnapshot) { $suite='RidingUEAdmission'; $reservation='riding-ue-admission-20261113'; $proofDate='20261113' }
if ($IncludeContentSettings) { $suite='RidingContentSettings'; $reservation='riding-content-settings-20261116'; $proofDate='20261116' }
if ($IncludeRiderPose) { $suite='RidingRiderPose'; $reservation='riding-rider-pose-20261117'; $proofDate='20261117' }
if ($IncludeDashPresentation) { $suite='RidingDashPresentation'; $reservation='riding-dash-presentation-20261117'; $proofDate='20261117' }
$proofRoot = Join-Path $workspace ('Saved/BuildChecks/' + $suite + '-' + $proofDate + '/' + $id)
$tempRoot = Join-Path $workspace 'Saved/RF'
$temp = Join-Path $tempRoot $id.Substring(0,8)
$project = Join-Path $temp 'Project'
$proof = [ordered]@{Passed=$false; Scope=('Isolated '+$suite+' module, not full game integration'); Head=''; Inputs=@(); Tests=@(); Cleanup=$null; Failure=$null}
$process = $null
. (Join-Path $workspace 'Scripts/Network/GuardianMelee2Artifacts.ps1')
function Write-Utf8([string]$Path, [string]$Text) {
    $null = [IO.Directory]::CreateDirectory((Split-Path -Parent $Path))
    [IO.File]::WriteAllText($Path, $Text, [Text.UTF8Encoding]::new($false))
}
function Save-Proof { Write-Utf8 (Join-Path $proofRoot 'Result.json') ($proof | ConvertTo-Json -Depth 10) }
function Assert-Reservation {
    $rows = @(Get-Content -Encoding UTF8 (Join-Path $workspace 'Docs/Online_RPG_Development_Roadmap.md') | Where-Object {$_ -match ('^\|[^|]* / '+[regex]::Escape($reservation)+' \|')})
    if ($rows.Count -ne 1) { throw 'Riding validation reservation missing' }
}
try {
    Assert-Reservation
    $null = [IO.Directory]::CreateDirectory($project)
    if ($IncludePresentation) {
        $proof.AssetInputs = @()
        foreach ($asset in @('Content/Characters/Animations/Packs/GreatswordComboPack/Demo/Mannequin/Character/Mesh/SK_Mannequin.uasset','Content/Characters/Animations/Packs/GreatswordComboPack/Demo/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton.uasset','Content/Characters/Animations/Packs/GreatswordComboPack/Demo/Mannequin/Character/Mesh/SK_Mannequin_PhysicsAsset.uasset','Content/Characters/Animations/Packs/GreatswordComboPack/Demo/Mannequin/Animations/ThirdPersonIdle.uasset','Content/Characters/Animations/Packs/GreatswordComboPack/Animations/RootMotion/Greatsword_Combo5_1_rm.uasset')) {
            $proof.AssetInputs += @{Path=$asset;SHA256=(Get-FileHash -LiteralPath (Join-Path $workspace $asset)).Hash}
        }
        $null = New-Item -ItemType Junction -Path (Join-Path $project 'Content') -Target (Join-Path $workspace 'Content')
    } else { $null = [IO.Directory]::CreateDirectory((Join-Path $project 'Content')) }
    $proof.Head = (git -C $workspace rev-parse HEAD).Trim()
    $files = @('Source/Project_RPG/Private/Tests/RPGRidingFoundationTests.cpp')
    foreach ($name in @('RPGRidingTypes','RPGRidingPolicy','RPGMountDefinition','RPGRidingStatePolicy')) {
        $files += 'Source/Project_RPG/Public/Riding/' + $name + '.h'
        $files += 'Source/Project_RPG/Private/Riding/' + $name + '.cpp'
    }
    if ($IncludeSession) {
        $files += 'Source/Project_RPG/Public/Riding/RPGRidingDashAdmission.h'
        $files += 'Source/Project_RPG/Private/Tests/RPGRidingSessionTests.cpp'
        $files += 'Source/Project_RPG/Public/Security/RPGServerRequestBudget.h'
        foreach ($name in @('RPGRidingRequestLedger','RPGRidingSession')) {
            $files += 'Source/Project_RPG/Private/Riding/' + $name + '.h'
            $files += 'Source/Project_RPG/Private/Riding/' + $name + '.cpp'
        }
    }
    if ($IncludeActors) {
        $files += @('Source/Project_RPG/Private/Tests/RPGRidingActorTests.h','Source/Project_RPG/Private/Tests/RPGRidingActorTests.cpp','Source/Project_RPG/Public/Component/PawnExtensionComponentBase.h','Source/Project_RPG/Private/Component/PawnExtensionComponentBase.cpp')
        foreach ($name in @('RPGRidingSessionComponent','RPGRidingComponent','RPGRidingWorldPolicy','RPGRidingRegionVolume','RPGRidingAbilityGate','RPGRidingConsumeLease','RPGRidingInteractionScope','RPGRidingTimedInteractionLease')) {
            $files += 'Source/Project_RPG/Public/Riding/' + $name + '.h'
            $files += 'Source/Project_RPG/Private/Riding/' + $name + '.cpp'
        }
    }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingAbilityPolicy.h','Source/Project_RPG/Public/Riding/RPGRidingDashMotionHost.h','Source/Project_RPG/Private/Riding/RPGRidingDashRuntime.h','Source/Project_RPG/Private/Riding/RPGRidingDashRuntime.cpp') }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingEmoteAdmission.h','Source/Project_RPG/Public/Riding/RPGGameplayAbility_RidingEmote.h','Source/Project_RPG/Private/Riding/RPGGameplayAbility_RidingEmote.cpp','Source/Project_RPG/Private/Riding/RPGRidingComponentEmote.cpp') }
    if ($IncludeLocalInteraction) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingLocalInteractionComponent.h','Source/Project_RPG/Private/Riding/RPGRidingLocalInteractionComponent.cpp','Source/Project_RPG/Public/Interface/InteractionInterface.h','Source/Project_RPG/Private/Interface/InteractionInterface.cpp','Source/Project_RPG/Private/Tests/RPGRidingLocalInteractionTests.h','Source/Project_RPG/Private/Tests/RPGRidingLocalInteractionTests.cpp','Source/Project_RPG/Private/Tests/RPGTestWorldCleanup.h') }
    if ($IncludeInteraction) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingInteractionTests.cpp' }
    if ($IncludeEmote) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingEmoteTests.cpp' }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGGameplayAbility_RidingDash.h','Source/Project_RPG/Private/Riding/RPGGameplayAbility_RidingDash.cpp') }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingDashRootMotion.h','Source/Project_RPG/Private/Riding/RPGRidingDashRootMotion.cpp') }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingDashGrant.h','Source/Project_RPG/Private/Riding/RPGRidingDashGrant.cpp') }
    if ($IncludeDashGrant) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingDashGrantTests.cpp' }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingMovementPrediction.h','Source/Project_RPG/Private/Riding/RPGRidingMovementPrediction.cpp') }
    if ($IncludeDashReplay) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingDashReplayTests.cpp' }
    if ($IncludeActors) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingDashIntent.h','Source/Project_RPG/Private/Riding/RPGRidingDashIntent.cpp','Source/Project_RPG/Private/Riding/RPGRidingDashGeometry.h','Source/Project_RPG/Private/Riding/RPGRidingDashGeometry.cpp','Source/Project_RPG/Private/Riding/RPGRidingDashPrediction.h','Source/Project_RPG/Private/Riding/RPGRidingDashPrediction.cpp') }
    if ($IncludeDashPrediction) { $files += @('Source/Project_RPG/Private/Tests/RPGRidingDashPredictionTests.h','Source/Project_RPG/Private/Tests/RPGRidingDashPredictionTests.cpp') }
    if ($IncludeDashGAS) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingDashAbilityTests.cpp' }
    if ($IncludeDashMotion) { $files += @('Source/Project_RPG/Private/Tests/RPGRidingDashMotionTests.h','Source/Project_RPG/Private/Tests/RPGRidingDashMotionTests.cpp','Source/Project_RPG/Private/Tests/RPGTestWorldCleanup.h') }
    if ($IncludeDashAdmission) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingDashAdmissionTests.cpp' }
    if ($IncludeConsume) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingConsumeTests.cpp' }
    if ($IncludeDamage) { $files += @('Source/Project_RPG/Public/Riding/RPGRidingDamageScope.h','Source/Project_RPG/Private/Riding/RPGRidingDamageScope.cpp','Source/Project_RPG/Private/Tests/RPGRidingDamageTests.h','Source/Project_RPG/Private/Tests/RPGRidingDamageTests.cpp') }
    if ($IncludeAbilities) { $files += @('Source/Project_RPG/Private/Tests/RPGRidingAbilityTests.h','Source/Project_RPG/Private/Tests/RPGRidingAbilityTests.cpp') }
    if ($IncludeWorld) { $files += 'Source/Project_RPG/Private/Tests/RPGRidingWorldTests.cpp' }
    if ($IncludePresentation) {
        $files += @('Source/Project_RPG/Public/Riding/RPGRidingPresentationComponent.h','Source/Project_RPG/Private/Riding/RPGRidingPresentationComponent.cpp','Source/Project_RPG/Private/Tests/RPGRidingPresentationTests.cpp','Source/Project_RPG/Public/Riding/RPGRidingAnimFrame.h','Source/Project_RPG/Private/Riding/RPGRidingAnimFrame.cpp')
    }
    if ($IncludeTimedInteraction) { $files+=@('Source/Project_RPG/Public/Riding/RPGRidingTimedInteractionComponent.h','Source/Project_RPG/Private/Riding/RPGRidingTimedInteractionComponent.cpp','Source/Project_RPG/Public/Interface/InteractionInterface.h','Source/Project_RPG/Private/Interface/InteractionInterface.cpp','Source/Project_RPG/Private/Tests/RPGRidingTimedInteractionTests.h','Source/Project_RPG/Private/Tests/RPGRidingTimedInteractionTests.cpp','Source/Project_RPG/Private/Tests/RPGTestWorldCleanup.h') }
    if ($IncludeActors) { $files+=@('Source/Project_RPG/Public/Riding/RPGRidingContentSettings.h','Source/Project_RPG/Private/Riding/RPGRidingContentSettings.cpp') }
    if ($IncludeContentSettings) { $files+='Source/Project_RPG/Private/Tests/RPGRidingContentSettingsTests.cpp' }
    $files=@($files|Select-Object -Unique)
    if ($IncludeActors) { $files += @('Source/Project_RPG/Private/Riding/RPGRidingSnapshot.h','Source/Project_RPG/Private/Riding/RPGRidingSnapshot.cpp','Source/Project_RPG/Public/Online/RPGDungeonConnectionRecovery.h') }
    if ($IncludeSnapshot) {
        $files += 'Source/Project_RPG/Private/Tests/RPGRidingSnapshotTests.cpp'
        if (!(Test-Path -LiteralPath $SnapshotWireFixture)) { throw 'IncludeSnapshot requires a real backend public response fixture' }
        $proof.BackendWire = @{Path=[IO.Path]::GetFullPath($SnapshotWireFixture);SHA256=(Get-FileHash -LiteralPath $SnapshotWireFixture).Hash}
        Copy-Item -LiteralPath $SnapshotWireFixture -Destination (Join-Path $project 'BackendWire.json')
    }
    foreach ($relative in $files) {
        $source = Join-Path $workspace $relative
        $destination = Join-Path $project $relative
        $hash = (Get-FileHash -LiteralPath $source).Hash
        $null = [IO.Directory]::CreateDirectory((Split-Path -Parent $destination))
        Copy-Item -LiteralPath $source -Destination $destination
        if ((Get-FileHash -LiteralPath $destination).Hash -ne $hash -or (Get-FileHash -LiteralPath $source).Hash -ne $hash) { throw 'Source changed during capture' }
        $proof.Inputs += @{Path=$relative; SHA256=$hash}
    }
    # Compile the actual feature files, with their real module/export names and UHT.
    # No shared project binaries, incomplete peer sources, content, or plugins are copied.
    Write-Utf8 (Join-Path $project 'RidingFoundation.uproject') @'
{"FileVersion":3,"EngineAssociation":"5.8","DisableEnginePluginsByDefault":true,"Plugins":[{"Name":"GameplayAbilities","Enabled":true}],"Modules":[{"Name":"Project_RPG","Type":"Runtime","LoadingPhase":"Default"}]}
'@
    if ($IncludePresentation) {
        $redirect = Get-Content -LiteralPath (Join-Path $workspace 'Config/DefaultEngine.ini') | Where-Object { $_ -match '^\+PackageRedirects=\(OldName="/Game/GreatswordComboPack/' }
        Write-Utf8 (Join-Path $project 'Config/DefaultEngine.ini') ("[CoreRedirects]`n$redirect`n")
    }
    if ($IncludeActors) {
        $cuePath = if ($IncludePresentation) { '/Game/Characters/Animations/Packs/GreatswordComboPack' } else { '/Game/' }
        Write-Utf8 (Join-Path $project 'Config/DefaultGame.ini') ("[/Script/GameplayAbilities.AbilitySystemGlobals]`n+GameplayCueNotifyPaths="+$cuePath+"`n")
    }
    if ($IncludeWorld -or $IncludeAbilities -or $IncludeConsume) {
        Write-Utf8 (Join-Path $project 'Config/DefaultGameplayTags.ini') @'
[/Script/GameplayTags.GameplayTagsSettings]
ImportTagsFromConfig=True
+GameplayTagList=(Tag="Riding.Test.A",DevComment="Test only")
+GameplayTagList=(Tag="Riding.Test.B",DevComment="Test only")
+GameplayTagList=(Tag="Player.Ability.Attack.Test",DevComment="Test only")
+GameplayTagList=(Tag="Player.Ability.TargetLock",DevComment="Test only")
+GameplayTagList=(Tag="Shared.Ability.Death",DevComment="Test only")
+GameplayTagList=(Tag="Shared.Ability.HitReact",DevComment="Test only")
+GameplayTagList=(Tag="InputTag.LightAttack.Test",DevComment="Test only")
+GameplayTagList=(Tag="InputTag.CustomAttack",DevComment="Test only")
'@
    }
    Write-Utf8 (Join-Path $project 'Source/RidingFoundationEditor.Target.cs') @'
using UnrealBuildTool;
public class RidingFoundationEditorTarget : TargetRules {
    public RidingFoundationEditorTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("Project_RPG");
    }
}
'@
    Write-Utf8 (Join-Path $project 'Source/Project_RPG/Project_RPG.Build.cs') @'
using UnrealBuildTool;
public class Project_RPG : ModuleRules {
    public Project_RPG(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new string[] {"Core", "CoreUObject", "Engine", "NetCore", "IrisCore", "GameplayTags", "GameplayAbilities", "GameplayTasks", "AIModule", "PhysicsCore", "HTTP", "Json", "DeveloperSettings"});
    }
}
'@
    Write-Utf8 (Join-Path $project 'Source/Project_RPG/Private/RidingFoundationModule.cpp') @'
#include "Modules/ModuleManager.h"
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Project_RPG, "RidingFoundation");
'@
    if ($IncludeActors) { Write-Utf8 (Join-Path $project 'Source/Project_RPG/Private/Riding/RidingSnapshotResolverFixture.cpp') @'
#include "Riding/RPGRidingSnapshot.h"
IRPGDungeonRecoveryHost* RPGRidingSnapshot::ResolveHost(UWorld*) { return nullptr; }
'@
    }
    $uproject = Join-Path $project 'RidingFoundation.uproject'
    if (!(Test-Path -LiteralPath (Join-Path $EngineRoot 'Engine/Build/InstalledBuild.txt'))) { throw 'This isolated runner requires an installed engine' }
    $build = Join-Path $EngineRoot 'Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe'
    $ubt = Join-Path $EngineRoot 'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll'
    # Unique minimal project/rules/intermediates/logs; consume installed engine outputs only.
    # Direct prebuilt UBT avoids Build.bat rebuilding shared tools or holding its global script lock.
    $buildArgs = @($ubt,'RidingFoundationEditor','Win64','Development',$uproject,'-NoMutex','-NoEngineChanges','-NoUBA','-UBADisableRemote',('-UBARootDir='+(Join-Path $temp 'Uba')),('-UBATraceOutputFile='+(Join-Path $temp 'Build.uba')),'-NoHotReloadFromIDE',('-MaxParallelActions='+$MaxParallelActions),('-log='+(Join-Path $proofRoot 'Build.log')))
    $proof.BuildCommand = @($build) + $buildArgs
    Save-Proof
    Write-Output ('Building isolated Riding foundation; proof: '+$proofRoot)
    & $build @buildArgs *> (Join-Path $proofRoot 'BuildConsole.log')
    $proof.BuildExit = $LASTEXITCODE
    if ($LASTEXITCODE -ne 0) { throw 'Isolated UHT/C++ build failed' }
    $proof.ModuleSHA256 = (Get-FileHash -LiteralPath (Join-Path $project 'Binaries/Win64/UnrealEditor-Project_RPG.dll')).Hash
    # Prevent editor startup from invoking the shared Build.bat QueryTargets path.
    $queryArgs = @($ubt,'-Mode=QueryTargets',('-Project='+$uproject),('-Output='+(Join-Path $project 'Intermediate/TargetInfo.json')),'-IncludeAllTargets','-DontIncludeParentAssembly','-DontIncludeProgramTargets','-NoMutex','-SkipRulesCompile','-NoLog')
    $proof.QueryCommand = @($build) + $queryArgs
    & $build @queryArgs *> (Join-Path $proofRoot 'Query.log')
    $proof.QueryExit = $LASTEXITCODE
    if ($LASTEXITCODE -ne 0) { throw 'Isolated target query failed' }
    $report = Join-Path $temp 'Report'
    $editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
    $editorArgs = @(('"'+$uproject+'"'),'/Engine/Maps/Entry',('-ExecCmds="Automation RunTests '+$testFilter+'"'),'-TestExit="Automation Test Queue Empty"','-unattended','-nullrhi','-nosound','-nosteam','-nop4','-nosplash','-NoLiveCoding','-DisablePython','-NoLoadingScreen','-Multiprocess','-DDC=(InstalledEnginePak,Local)',('-LocalDataCachePath="'+(Join-Path $temp 'Cache')+'"'),('-ShaderWorkingDir="'+(Join-Path $temp 'Shaders')+'"'),('-UserDir="'+(Join-Path $temp 'User')+'"'),('-abslog="'+(Join-Path $proofRoot 'Native.log')+'"'),('-ReportExportPath="'+$report+'"'))
    if ($IncludeSnapshot) { $editorArgs += ('-RidingSnapshotWire="'+(Join-Path $project 'BackendWire.json')+'"') }
    $proof.NativeCommand = @($editor) + $editorArgs
    Save-Proof
    $process = Start-Process $editor -ArgumentList $editorArgs -WindowStyle Hidden -PassThru
    $null = $process.Handle
    $deadline = [DateTime]::UtcNow.AddSeconds(300)
    while (!$process.HasExited) {
        if ([DateTime]::UtcNow -ge $deadline) { throw 'Owned automation timed out' }
        $null = $process.WaitForExit(200)
    }
    $process.WaitForExit()
    $proof.NativeExit = $process.ExitCode
    if ($process.ExitCode -ne 0) { throw 'Native test process failed' }
    $result = Get-Content -LiteralPath (Join-Path $report 'index.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $proof.Tests = @($result.tests | Select-Object fullTestPath,state,errors,warnings)
    $expected = @('Values','CanonicalState','AdmissionGuards','Transitions','Authoring') | ForEach-Object {'ProjectRPG.Riding.Foundation.'+$_}
    if ($IncludeSession) {
        $expected += @('LedgerReplay','LedgerBounds','Admission','SnapshotValidation','Requests','Lifetime') | ForEach-Object {'ProjectRPG.Riding.Session.'+$_}
    }
    if ($IncludeActors) {
        $expected += @('Transitions','Lifetime','Reentry','Results') | ForEach-Object {'ProjectRPG.Riding.Actors.'+$_}
    }
    if ($IncludeContentSettings) { $expected += @('Defaults','Policy','Catalog','CatalogRejection','Components','Overrides') | ForEach-Object {'ProjectRPG.Riding.Content.'+$_} }
    if ($IncludePresentation) {
        $expected += @('Async','Lifecycle','Replacement','Failure','Reentry','RiderPoseTransform','RiderPoseLifecycle','RiderPoseInvalidFrame','EmotePlayback','EmoteOwnership','EmoteRootMotion','DashPlayback','DashTransitions','DashRejection') | ForEach-Object {'ProjectRPG.Riding.Presentation.'+$_}
    }
    if ($IncludeWorld) {
        $expected += @('DefaultAndLifecycle','SweptPath','RestrictionIntersection','AuthorityTransitions') | ForEach-Object {'ProjectRPG.Riding.World.'+$_}
    }
    if ($IncludeAbilities) { $expected += @('Classification','GASActivation','AttackPressAndRelease','SharedInputAndSkill') | ForEach-Object {'ProjectRPG.Riding.Ability.'+$_} }
    if ($IncludeConsume) { $expected += @('MutualExclusion','PendingAndCallbackPin','IndependentReservations','PawnAndBounds') | ForEach-Object {'ProjectRPG.Riding.Consume.'+$_} }
    if ($IncludeDashMotion) { $expected += @('Travel','Boundaries','Ownership','Preemption','Callbacks') | ForEach-Object {'ProjectRPG.Riding.DashMotion.'+$_} }
    if ($IncludeDashGAS) { $expected += @('Grant','Activation','Cancel','Lifetime','Reentry','DirectionAndRejection') | ForEach-Object {'ProjectRPG.Riding.DashGAS.'+$_} }
    if ($IncludeDashReplay) { $expected += @('Identity','Wire','Ownership','SavedMove','RepNotify') | ForEach-Object {'ProjectRPG.Riding.DashReplay.'+$_} }
    if ($IncludeDashGrant) { $expected += @('Wire','Identity','Lifecycle','Activation','OwnerOrdering','Callback') | ForEach-Object {'ProjectRPG.Riding.DashGrant.'+$_} }
    if ($IncludeDashPrediction) { $expected += @('Wire','ReflectedWire','EmotePreemption','LocalMovement','ServerIntent','Rejection','Reconcile','Replay','Boundaries','Lifetime') | ForEach-Object {'ProjectRPG.Riding.DashPrediction.'+$_} }
    if ($IncludeTimedInteraction) { $expected += @('ServerLifetime','CancellationTokens','PreflightAndEarlyFinish','ServerInvalidation','ClientOrdering','ClientCancellation','Wire') | ForEach-Object {'ProjectRPG.Riding.TimedInteraction.'+$_} }
    if ($IncludeLocalInteraction) { $expected += @('Approval','RejectionAndReplay','ClientOrdering','Cancellation','Lifetime','Wire') | ForEach-Object {'ProjectRPG.Riding.LocalInteraction.'+$_} }
    if ($IncludeInteraction) { $expected += @('ValidationBeforeDismount','DismountAndSingleExecution','TargetChangeAfterDismount','PossessionAndEpoch','TransitionReentry','FailureAndLifetime','ActiveActions') | ForEach-Object {'ProjectRPG.Riding.Interaction.'+$_} }
    if ($IncludeEmote) { $expected += @('Admission','Movement','DashPreemption','Guards','Lifecycle','Callbacks','AvatarLifetime') | ForEach-Object {'ProjectRPG.Riding.Emote.'+$_} }
    if ($IncludeDashAdmission) { $expected += @('Approval','Reentry','Endings','Lifetime') | ForEach-Object {'ProjectRPG.Riding.DashAdmission.'+$_} }
    if ($IncludeDamage) { $expected += @('HealthAndShield','RejectedAndNested','AuthorityAndTeams','PawnAndIdentity') | ForEach-Object {'ProjectRPG.Riding.Damage.'+$_} }
    if ($IncludeDamage) { $expected += @('ActiveEffect','RejectedEffects','CallbackAndNesting') | ForEach-Object {'ProjectRPG.Riding.Control.'+$_} }
    if ($IncludeSnapshot) { $expected += @('Wire','Malformed','Actor','Stale','Failure','Expiry','Transport') | ForEach-Object {'ProjectRPG.Riding.Snapshot.'+$_} }
    if ((Compare-Object $expected @($proof.Tests.fullTestPath)) -or @($proof.Tests | Where-Object {$_.state -ne 'Success' -or $_.errors -ne 0 -or $_.warnings -ne 0}).Count) { throw 'Missing or failing native cases' }
    foreach ($inputFile in $proof.Inputs) {
        if ((Get-FileHash -LiteralPath (Join-Path $workspace $inputFile.Path)).Hash -ne $inputFile.SHA256) { throw 'Original source changed during validation' }
    }
    if ($IncludePresentation) {
        foreach ($asset in $proof.AssetInputs) {
            if ((Get-FileHash -LiteralPath (Join-Path $workspace $asset.Path)).Hash -ne $asset.SHA256) { throw 'Read-only source asset changed' }
        }
    }
    $proof.Passed = $true
} catch { $proof.Failure = $_.Exception.Message }
finally {
    $released = $true
    if ($process) {
        try {
            if (!$process.HasExited) { $process.Kill() }
            if (!$process.WaitForExit(10000)) { throw 'Owned test process still alive' }
        } catch { $released=$false; $proof.Failure=$_.Exception.Message }
    }
    try {
        Assert-Reservation
        if (!$released) { throw 'Cannot clean active runtime' }
        if (Test-Path -LiteralPath $temp) { $proof.Cleanup = Remove-GuardianProbeArtifact $temp $tempRoot }
    } catch { $proof.Failure=$_.Exception.Message }
    $proof.CleanupComplete = !(Test-Path -LiteralPath $temp)
    $proof.HistoricalHashesOnly = $true
    $proof.Passed = $proof.Passed -and !$proof.Failure -and $proof.CleanupComplete
    Save-Proof
    Write-Output ('Passed='+$proof.Passed+'; proof='+$proofRoot)
}
if (!$proof.Passed) { throw $proof.Failure }
