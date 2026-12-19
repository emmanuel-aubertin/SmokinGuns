@echo off
rem Launch the Smokin' Guns Daemon port built in build\
rem (see README.md, "Build on Windows").
rem
rem SG_DATA: folder holding smokinguns\{sg-pak0,included-fanpak0,baseq3.pak0}_1.1.dpk
rem          (copies of the 1.1 .pk3 files). Default: %USERPROFILE%\Games\SmokinGuns\daemon-pkg
rem SG_HOME: settings folder. Default: %APPDATA%\SmokinGuns-Daemon
rem
rem Extra arguments go to the engine, e.g. run-windows.bat -set r_fullscreen 0

setlocal
cd /d "%~dp0"

if not defined SG_DATA set "SG_DATA=%USERPROFILE%\Games\SmokinGuns\daemon-pkg"
if not defined SG_HOME set "SG_HOME=%APPDATA%\SmokinGuns-Daemon"

rem Visual Studio puts the programs in build\Release, Ninja in build\
set "EXE=build\daemon.exe"
if exist "build\Release\daemon.exe" set "EXE=build\Release\daemon.exe"
if not exist "%EXE%" (
	echo No daemon.exe in build\ or build\Release\: build the game first.
	exit /b 1
)

rem sg2, the new textures and skies (misc\radiant\sg2-add.py): loaded with
rem every map, devmap only loads the map's own pak and the maps/ of the others
set "EXTRA="
if exist "%SG_DATA%\smokinguns\sg2.pk3dir" set "EXTRA=smokinguns/sg2"

"%EXE%" -homepath "%SG_HOME%" ^
	-pakpath pkg -pakpath "%SG_DATA%" ^
	-set fs_basepak smokinguns/sgpx -set fs_legacypaks 1 ^
	-set fs_extrapaks "%EXTRA%" ^
	-set vm.sgame.type 3 -set vm.cgame.type 3 ^
	%*
