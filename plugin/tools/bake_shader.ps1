# Procedural Combat Scars - compiles the painting shader (shaders\PCS\Bake.hlsl) once, here: the game never does
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$fxc = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe'
Set-Location "$root\shaders"
& $fxc /nologo /O3 /T vs_5_0 /E vs /I . /Fo PCS\Bake_vs.cso PCS\Bake.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E ps /I . /Fo PCS\Bake_ps.cso PCS\Bake.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E slope /I . /Fo PCS\Bake_slope.cso PCS\Bake.hlsl; if ($LASTEXITCODE) { exit 1 }
# ENB edition: the scars put into copies of the skin's own textures (Merge.hlsl)
& $fxc /nologo /O3 /T vs_5_0 /E vs /I . /Fo PCS\Merge_vs.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T vs_5_0 /E full /I . /Fo PCS\Merge_full.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E copy /I . /Fo PCS\Merge_copy.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E colour /D MODELSPACENORMALS /I . /Fo PCS\Merge_colour.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E normal /D MODELSPACENORMALS /I . /Fo PCS\Merge_msn.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E normal /I . /Fo PCS\Merge_tangent.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
# 0.2.0: a model-space body's specular map; a fur shell's colour (the coat opens along the wound)
& $fxc /nologo /O3 /T ps_5_0 /E specular /D MODELSPACENORMALS /I . /Fo PCS\Merge_specular.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
& $fxc /nologo /O3 /T ps_5_0 /E colour /D MODELSPACENORMALS /D DO_ALPHA_TEST /I . /Fo PCS\Merge_fur.cso PCS\Merge.hlsl; if ($LASTEXITCODE) { exit 1 }
