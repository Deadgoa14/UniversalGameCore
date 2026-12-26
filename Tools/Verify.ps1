param(
    [string]$Engine = $env:UGC_ENGINE,
    [switch]$Package,
    [switch]$Audio,
    [switch]$WithMVVM
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (Test-Path "$Root\Examples\UniversalGameStarter\UniversalGameStarter.uproject") {
    $LocalSdk=Join-Path $Root 'Saved\UE59SDK'
    if (!$env:UE_SDKS_ROOT -and (Test-Path "$LocalSdk\HostWin64\Win64\VS2026\*\bin\Hostx64\x64\cl.exe")) {
        $env:UE_SDKS_ROOT=$LocalSdk
    }
    $Root=Join-Path $Root 'Examples\UniversalGameStarter'
}
$Project=Join-Path $Root 'UniversalGameStarter.uproject'
$Version=(Get-Content -LiteralPath $Project -Raw -Encoding UTF8 | ConvertFrom-Json).EngineAssociation
if (!$Engine) {
    $Manifest=Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $Manifest) {
        $Engine=(Get-Content -Raw -Encoding UTF8 $Manifest | ConvertFrom-Json).InstallationList |
            Where-Object AppName -eq "UE_$Version" | Select-Object -First 1 -ExpandProperty InstallLocation
    }
}
if (!$Engine) { throw "Supply -Engine with the path to UE $Version" }
if (Test-Path "$Engine\Engine\Build\Build.version") { $Engine=Join-Path $Engine 'Engine' }
$Build=Get-Content -Raw -Encoding UTF8 "$Engine\Build\Build.version" | ConvertFrom-Json
if ("$($Build.MajorVersion).$($Build.MinorVersion)" -ne $Version) { throw "Expected UE $Version" }
$Output=Join-Path $Root 'Saved'
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$Editor=Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
& "$Engine\Build\BatchFiles\Build.bat" UniversalGameStarterEditor Win64 Development "-Project=$Project" -gather -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE) { throw "Editor build failed ($LASTEXITCODE)" }
$Log=Join-Path $Output 'verification.log'
& $Editor $Project -unattended -ModelContextProtocolPort=18128 -culture=en -nosplash -NoSound -NullRHI "-abslog=$Log" '-ExecCmds=Automation RunTests UGC.+UAP.' '-TestExit=Automation Test Queue Empty'
$Passed=@(Select-String -LiteralPath $Log -Pattern 'Result=\{Success\}.*Path=\{(UGC|UAP)\.')
if ($LASTEXITCODE -or $Passed.Count -lt 26 -or (Select-String -LiteralPath $Log -Pattern 'Result=\{Fail' -Quiet)) { throw "Check $Log" }
Write-Output "$($Passed.Count) project tests passed"
if ($WithMVVM -and !($Passed.Line -match 'UGC\.Optional\.Adapter')) {
    throw 'Missing optional adapter test'
}
if (!$WithMVVM -and (Select-String -LiteralPath $Log -Pattern 'Mounting Engine plugin ModelViewViewModel|InternalLoadLibrary: .ModelViewViewModel.' -Quiet)) {
    throw 'MVVM is being loaded indirectly. Check enabled engine plugins.'
}
if ($Package) {
    & "$Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -platform=Win64 -clientconfig=Development -build -nocompileeditor -skipbuildeditor -cook -stage -pak -package -unattended -utf8output
    if ($LASTEXITCODE) { throw 'Packaging failed' }
    # Inspect actual game linker inputs, independent of the editor build.
    $Response=Join-Path $Root 'Intermediate/Build/Win64/x64/UniversalGameStarter/Development/UniversalGameStarter.exe.rsp'
    $LinkInputs=Get-Content -LiteralPath $Response -Raw
    if ($LinkInputs -notmatch 'UniversalGameCore' -or
        $LinkInputs -match 'Universal(GameCore|GameUI|ActorPool|Achievements|GameData|HotUpdate|GameEvents|Interaction|Dialogue|Quest)Editor|UGCLocalizationPanel|UGCSourceScanner|UGCTranslationAudit|EditorLanguageTests') {
        throw 'Unexpected runtime linker inputs. Check editor module isolation.'
    }
    Write-Output 'Game linker inputs exclude all ten editor modules.'
}
$UserDir=Join-Path $Output ('UGC_Automation_'+[guid]::NewGuid().ToString('N'))
foreach ($Run in 'first','restart') {
    $Log=Join-Path $Output "verification-$Run.log"
    $Params=@('-game','-unattended','-ModelContextProtocolPort=18128','-RenderOffscreen','-nosplash','-NoSound','-windowed','-ResX=1440','-ResY=810','-UGCAutomation','-UGCDeep','-UGCShots','-ExecCmds=UGC.Smoke',('-UserDir="'+$UserDir+'"'),('-abslog="'+$Log+'"'))
    if ($Audio) { $Params=@($Params | Where-Object { $_ -ne '-NoSound' }) + @('-AudioMixer','-UGCAudio') }
    if ($Package) { $Exe=Join-Path $Output 'StagedBuilds\Windows\UniversalGameStarter\Binaries\Win64\UniversalGameStarter.exe' }
    else { $Exe=$Editor; $Params=@('"'+$Project+'"')+$Params }
    $Proc=Start-Process -FilePath $Exe -WindowStyle Hidden -ArgumentList $Params -PassThru
    if (!$Proc.WaitForExit(240000)) { Stop-Process -Id $Proc.Id -ErrorAction SilentlyContinue; throw "Test timeout. Check $Log" }
    if ($Proc.ExitCode -or !(Select-String -LiteralPath $Log -SimpleMatch 'UGC_SMOKE_PASS' -Quiet)) { throw "Check $Log" }
    Write-Output "$Run passed"
}
Write-Output "Isolated test profile: $UserDir"
