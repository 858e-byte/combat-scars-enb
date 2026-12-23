# Combat Scars, ENB edition - builds the test zip in plugin\dist (install it with Vortex or MO2)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$ver = '0.3.2'
$stage = "$root\dist\stage"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force "$stage\SKSE\Plugins", "$stage\Shaders\PCS" | Out-Null
Copy-Item "$root\build\windows\x64\release\ProceduralCombatScarsENB.dll", "$root\data\SKSE\Plugins\ProceduralCombatScarsENB.ini", "$root\data\SKSE\Plugins\ProceduralCombatScarsENB_Care.ini" "$stage\SKSE\Plugins\"
# no Scars.hlsli: nothing goes into the game's shaders; only the painting and the merging, compiled here
Copy-Item "$root\shaders\PCS\Bake_vs.cso", "$root\shaders\PCS\Bake_ps.cso", "$root\shaders\PCS\Bake_aside.cso", "$root\shaders\PCS\Bake_slope.cso", "$root\shaders\PCS\Merge_*.cso" "$stage\Shaders\PCS\"
Copy-Item "$root\data\ProceduralCombatScarsENB_DISTR.ini" "$stage\"
Copy-Item -Recurse "$root\data\meshes", "$root\data\textures" "$stage\"  # the roll of bandage held in the hand
Copy-Item "$root\LICENSE.txt", "$root\THIRD_PARTY.txt" "$stage\"
# nothing of the PC it was built on goes out: its user, its name, its folders, an address
$private = @($env:USERNAME, $env:COMPUTERNAME, $env:USERPROFILE, (Split-Path $root -Parent), '@gmail.') | Where-Object { $_ }
foreach ($f in Get-ChildItem -Recurse -File $stage) {
	$bytes = [IO.File]::ReadAllBytes($f.FullName)
	$text = [Text.Encoding]::GetEncoding(28591).GetString($bytes) -replace "`0", ''  # wide characters too
	foreach ($p in $private) {
		if ($text.IndexOf($p, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "private information in $($f.Name): no zip made" }
	}
}
$zip = "$root\dist\CombatScarsENB_$ver.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Remove-Item -Recurse -Force $stage
Get-Item $zip | Select-Object FullName, Length
