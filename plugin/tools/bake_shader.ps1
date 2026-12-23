# Procedural Combat Scars - compiles the painting shader (shaders\PCS\Bake.hlsl) once, here: the game never does
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$fxc = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe'
Set-Location "$root\shaders"
# at once: two of them take a minute each. Then, ENB edition: the scars put into copies of the skin's own textures (Merge.hlsl): the colour, a
# model-space or tangent-space normal, a model-space body's specular map, a fur shell's colour (the coat opens along the wound)
$all = foreach ($p in @(
		@('vs_5_0', 'vs', 'Bake', 'vs', ''), @('ps_5_0', 'ps', 'Bake', 'ps', ''), @('ps_5_0', 'aside', 'Bake', 'aside', ''), @('ps_5_0', 'slope', 'Bake', 'slope', ''),
		@('vs_5_0', 'vs', 'Merge', 'vs', ''), @('vs_5_0', 'full', 'Merge', 'full', ''), @('ps_5_0', 'copy', 'Merge', 'copy', ''),
		@('ps_5_0', 'colour', 'Merge', 'colour', '/D MODELSPACENORMALS'), @('ps_5_0', 'normal', 'Merge', 'msn', '/D MODELSPACENORMALS'), @('ps_5_0', 'normal', 'Merge', 'tangent', ''),
		@('ps_5_0', 'specular', 'Merge', 'specular', '/D MODELSPACENORMALS'), @('ps_5_0', 'colour', 'Merge', 'fur', '/D MODELSPACENORMALS /D DO_ALPHA_TEST'))) {
	Start-Process $fxc "/nologo /O3 /T $($p[0]) /E $($p[1]) $($p[4]) /I . /Fo PCS\$($p[2])_$($p[3]).cso PCS\$($p[2]).hlsl" -NoNewWindow -PassThru | ForEach-Object { $null = $_.Handle; $_ }
}
$all | ForEach-Object { $_.WaitForExit() }
if ($all | Where-Object { $_.ExitCode -ne 0 }) { exit 1 }
