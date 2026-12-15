<#
.SYNOPSIS
    omnicapsule-gen1-3 — Windows PowerShell build wrapper (delegates to Git Bash scripts/build.sh).
.EXAMPLE
    .\build.ps1 -Game red
    .\build.ps1 -Games "red,crystal,emerald" -NoShaders
    .\build.ps1 -Rom "C:\Roms\PokemonRed.gb"
    .\build.ps1 -DispatcherOnly -NoShaders
    .\build.ps1 -ToolOnly
#>
param(
    [string]$Game = "",
    [string]$Games = "",
    [string[]]$Rom = @(),
    [string]$RomsDir = "",
    [string]$Dist = "",
    [switch]$DispatcherOnly,
    [switch]$ToolOnly,
    [switch]$NoShaders,
    [switch]$Clean,
    [switch]$NoKeep
)

$bash = Join-Path ${env:ProgramFiles} "Git\bin\bash.exe"
if (-not (Test-Path $bash)) { $bash = "bash" }
$script = Join-Path $PSScriptRoot "scripts/build.sh"

$opts = @()
if ($Game)           { $opts += @("--game", $Game) }
if ($Games)          { $opts += @("--games", $Games) }
foreach ($r in $Rom) { if ($r) { $opts += @("--rom", $r) } }
if ($RomsDir)        { $opts += @("--roms-dir", $RomsDir) }
if ($Dist)           { $opts += @("--dist", $Dist) }
if ($DispatcherOnly) { $opts += "--dispatcher-only" }
if ($ToolOnly)       { $opts += "--tool-only" }
if ($NoShaders)      { $opts += "--no-shaders" }
if ($Clean)          { $opts += "--clean" }
if ($NoKeep)         { $opts += "--no-keep" }

& $bash $script @opts
exit $LASTEXITCODE
