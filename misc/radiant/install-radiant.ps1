# Install the Smokin' Guns gamepack into NetRadiant-custom (Windows).
#
#   powershell -ExecutionPolicy Bypass -File misc\radiant\install-radiant.ps1
#
# -Radiant: NetRadiant-custom's folder (radiant.exe, q3map2.exe).
#           Default: %LOCALAPPDATA%\Programs\netradiant-custom
#           (https://github.com/Garux/netradiant-custom/releases)
# -SG11:    the Smokin' Guns 1.1 install, for its .pk3 textures.
#           Default: C:\Program Files (x86)\Smokin' Guns
# -Data:    the Daemon port's data folder (see README.md).
#           Default: %USERPROFILE%\Games\SmokinGuns\daemon-pkg
#
# Run it again after changing the gamepack or the QUAKED comments.

param(
    [string]$Radiant = "$env:LOCALAPPDATA\Programs\netradiant-custom",
    [string]$SG11 = "${env:ProgramFiles(x86)}\Smokin' Guns",
    [string]$Data = "$env:USERPROFILE\Games\SmokinGuns\daemon-pkg"
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot

if (-not (Test-Path "$Radiant\radiant.exe")) { throw "No radiant.exe in $Radiant (-Radiant)" }
if (-not (Test-Path "$SG11\smokinguns\sg_pak0.pk3")) { throw "No smokinguns\sg_pak0.pk3 in $SG11 (-SG11)" }
if (-not (Test-Path "$Data\smokinguns")) { throw "No smokinguns folder in $Data (-Data)" }
$python = (Get-Command python -ErrorAction Stop).Source

# Entity definitions from the QUAKED comments in code/game
& $python "$here\gen-entities.py"
if ($LASTEXITCODE) { throw "gen-entities.py failed" }

& $python -c "import PIL" 2>$null
if ($LASTEXITCODE) { Write-Warning "Pillow is missing (python -m pip install pillow): the .tex colours will be white" }

function Fill([string]$text) {
    $text.Replace('@SG_DATA@', ($Data -replace '\\', '/')).
          Replace('@SG11@', ($SG11 -replace '\\', '/')).
          Replace('@PYTHON@', $python)
}
$utf8 = New-Object System.Text.UTF8Encoding($false)

$pack = "$Radiant\gamepacks"
New-Item -ItemType Directory -Force "$pack\games", "$pack\smokinguns.game\smokinguns" | Out-Null
[IO.File]::WriteAllText("$pack\games\smokinguns.game",
    (Fill ([IO.File]::ReadAllText("$here\gamepack\games\smokinguns.game"))), $utf8)
[IO.File]::WriteAllText("$pack\smokinguns.game\default_build_menu.xml",
    (Fill ([IO.File]::ReadAllText("$here\gamepack\smokinguns.game\default_build_menu.xml"))), $utf8)
Copy-Item "$here\gamepack\smokinguns.game\smokinguns\entities.def" "$pack\smokinguns.game\smokinguns\" -Force
Copy-Item "$here\sg-texfile.py" "$Radiant\" -Force

# q3map2 with -hdr (build-q3map2.sh), for the build menu's HDR entries. It
# goes beside the stock q3map2.exe, whose DLLs it uses.
$hdr = "$here\..\..\build\netradiant-custom\install\q3map2.exe"
if (Test-Path $hdr) { Copy-Item $hdr "$Radiant\q3map2-hdr.exe" -Force }
else { Write-Warning "No patched q3map2 (misc/radiant/build-q3map2.sh): the build menu's HDR entries will not run" }

Write-Host "Smokin' Guns gamepack installed in $pack"
Write-Host "Start $Radiant\radiant.exe and pick the game ""Smokin' Guns""."
