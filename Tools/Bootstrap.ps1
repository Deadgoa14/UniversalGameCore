# Asset-free distribution only. Build all UE packages with the recipient's engine.
[CmdletBinding()]
param([string]$Engine, [switch]$OpenEditor)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Root 'UniversalGameStarter.uproject'
$Version = (Get-Content -Raw -Encoding UTF8 -LiteralPath $Project | ConvertFrom-Json).EngineAssociation
$Marker = Join-Path $Root 'PortableEngine.txt'
if (!(Test-Path $Marker) -or (Get-Content $Marker -Raw).Trim() -ne $Version) {
    throw 'Use a fresh portable source archive. Never run this over an existing project.'
}
if (!$Engine) { $Engine = $env:UGC_ENGINE }
if (!$Engine) {
    $launcher = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $launcher) {
        $Engine = (Get-Content -Raw -LiteralPath $launcher -Encoding UTF8 | ConvertFrom-Json).InstallationList |
            Where-Object AppName -eq "UE_$Version" | Select-Object -First 1 -ExpandProperty InstallLocation
    }
}
if (!$Engine) {
    $Engine = (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Version" -ErrorAction SilentlyContinue).InstalledDirectory
}
if (!$Engine) { $Engine = "$env:ProgramFiles\Epic Games\UE_$Version" }
if (Test-Path -LiteralPath "$Engine\Engine\Build\Build.version") { $Engine = Join-Path $Engine 'Engine' }
if (!(Test-Path -LiteralPath "$Engine\Build\Build.version")) {
    throw "UE $Version was not found. Set UGC_ENGINE to the installation directory or use -Engine."
}
$Build = Get-Content -LiteralPath "$Engine\Build\Build.version" -Raw -Encoding UTF8 | ConvertFrom-Json
if ("$($Build.MajorVersion).$($Build.MinorVersion)" -ne $Version) { throw "Expected UE $Version. Verify UGC_ENGINE." }
$Editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$Python = Join-Path $Engine 'Binaries\ThirdParty\Python3\Win64\python.exe'
if (!(Test-Path -LiteralPath $Python)) {
    # UE 5.9 puts the Python version between Python3 and Win64.
    $Python=Get-ChildItem -Path "$Engine\Binaries\ThirdParty\Python3\*\Win64\python.exe" -File |
        Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
    if (!$Python) { throw 'Bundled Python interpreter not found' }
}
foreach ($File in @($Editor,$Python,"$Engine\Build\BatchFiles\Build.bat")) {
    if (!(Test-Path -LiteralPath $File)) { throw "Missing engine component $File" }
}
$Saved = Join-Path $Root 'Saved'
foreach ($Folder in @('Saved','Content')) {
    [IO.Directory]::CreateDirectory((Join-Path $Root $Folder)) | Out-Null
}
function Invoke-GenerationStep([string]$Name,[string[]]$Options) {
    $Log=Join-Path $Saved "Bootstrap-$Name.log"
    Write-Host "Generating $Name ..."
    & $Editor $Project -unattended -nosplash -NoSound -NullRHI -culture=en -UGCSeedAssets "-abslog=$Log" @Options
    if ($LASTEXITCODE -or !(Test-Path -LiteralPath $Log) -or (Select-String -LiteralPath $Log -Pattern 'LogPython: Error:|Fatal error:|LogSavePackage: Error:' -Quiet)) {
        throw "Generation failed. Check $Log"
    }
}
$Ready = Join-Path $Saved 'Bootstrap-Ready.txt'
if (!(Test-Path $Ready)) {
    if (Test-Path "$Root\Content\UniversalGameStarter\Maps\L_MainMenu.umap") {
        throw 'Partial generation detected. Extract into a new empty folder to protect existing assets.'
    }
    Write-Host "Building the editor target for UE $Version. See Saved\Bootstrap-Build.log"
    & "$Engine\Build\BatchFiles\Build.bat" UniversalGameStarterEditor Win64 Development "-Project=$Project" -gather -WaitMutex -NoHotReloadFromIDE *> "$Saved\Bootstrap-Build.log"
    if ($LASTEXITCODE) {
        Get-Content "$Saved\Bootstrap-Build.log" -Tail 28
        throw 'Editor build failed. Check the MSVC C++ toolchain and Windows SDK.'
    }
    & $Python "$PSScriptRoot\sounds.py"
    if ($LASTEXITCODE) { throw 'Audio source generation failed' }
    foreach ($Step in @('seed','content','arena_art','examples','features','story')) {
        Invoke-GenerationStep $Step @('-run=pythonscript',"-script=$PSScriptRoot\$Step.py")
    }
    Invoke-GenerationStep 'Gather' @('-run=GatherText','-config=Config/Localization/UGCore_Gather.ini;Config/Localization/UGCore_Export.ini')
    & $Python "$PSScriptRoot\translate.py"
    if ($LASTEXITCODE) { throw 'Localization table verification failed' }
    Invoke-GenerationStep 'Compile' @('-run=GatherText','-config=Config/Localization/UGCore_Import.ini;Config/Localization/UGCore_Compile.ini')
    & $Python "$PSScriptRoot\check.py"
    if ($LASTEXITCODE) { throw 'Distribution check failed' }
    Set-Content -LiteralPath $Ready -Value $Version -Encoding ASCII
}
Write-Host "Ready for UE $Version. Open $Project"
if ($OpenEditor) {
    Start-Process -FilePath "$Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList ('"'+$Project+'"')
}
