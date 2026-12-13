$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$hits = & $vswhere -all -products * -requires Microsoft.Component.MSBuild -property installationPath
Write-Output "INSTALLATIONS:"
$hits
$vs = $hits | Select-Object -First 1
$msbuild = Join-Path $vs 'MSBuild\Current\Bin\MSBuild.exe'
Write-Output "MSBUILD: $msbuild"
if (-not (Test-Path $msbuild)) { exit 1 }
& $msbuild 'd:\appken\HKRobRun\HK.sln' /p:Configuration=Release /p:Platform=x64 /m /v:m /nologo
exit $LASTEXITCODE
