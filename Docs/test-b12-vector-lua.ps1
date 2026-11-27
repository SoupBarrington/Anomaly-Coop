$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$exports=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_Objects_script.cpp') -Raw
foreach($method in @('STATE_Read','UPDATE_Read')) {
    if(!$exports.Contains('.def("'+$method+'", &BaseType::'+$method+', &WrapType::'+$method+'_static, script_capture_write<CSE_Abstract>())')) { throw "Missing packet reader capture policy: $method" }
}
$macros=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_script_macroses.h') -Raw
if(!$macros.Contains('.def("STATE_Read", &a::STATE_Read, &b::STATE_Read_static, script_capture_write<CSE_Abstract>())')) { throw 'Missing derived STATE_Read capture policy' }
$out=Join-Path $root '.graphify-build/b12-tests'
if(!$exports.Contains('.def("set_visual_name", &set_visual_name, script_capture_write<CSE_Visual>())')) { throw 'Missing visual observer' }
$itemExports=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_Objects_ALife_Items_script.cpp') -Raw
if(!$itemExports.Contains('.def("add_upgrade", &add_upgrade, script_capture_write<CSE_ALifeInventoryItem>())')) { throw 'Missing upgrade observer' }
$creatureExports=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrserver_objects_alife_monsters_script3.cpp') -Raw
foreach($field in @('team','squad','group')) {
    if(!$creatureExports.Contains('.def_readwrite("'+$field+'", &CSE_ALifeCreatureAbstract::s_'+$field+', luabind::detail::policy_cons<>(), script_capture_write<CSE_Abstract>())')) { throw "Missing creature field observer: $field" }
}
$monsterExports=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_Objects_ALife_Monsters_script4.cpp') -Raw
foreach($setter in @('clear_smart_terrain','smart_terrain_task_activate','smart_terrain_task_deactivate','travel_speed2','current_level_travel_speed2')) {
    if(!$monsterExports.Contains('&'+$setter+', script_capture_write<CSE_Abstract>())')) { throw "Missing monster setter observer: $setter" }
}
if(!$monsterExports.Contains('&CSE_ALifeMonsterAbstract::m_smart_terrain_id, luabind::detail::policy_cons<>(), script_capture_write<CSE_Abstract>())')) { throw 'Missing smart terrain property observer' }
$rotationExports=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrGame/memory_space_script.cpp') -Raw
foreach($field in @('yaw','pitch')) {
    if(!$rotationExports.Contains('&SRotation::'+$field+', luabind::detail::policy_cons<>(), script_capture_write<SRotation>())')) { throw "Missing rotation observer: $field" }
}
New-Item -ItemType Directory -Path $out -Force | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'tests/b12-vector-lua.cpp') $out
$commands=@'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul
cl /I"..\..\Engine\xray-monolith\sdk\include" /nologo /EHsc /std:c++17 /MD /DNDEBUG /DLUABIND_NO_EXCEPTIONS /D_SECURE_SCL=0 /I"..\..\Engine\xray-monolith\src\3rd party" /I"..\..\Engine\xray-monolith\src\3rd party\luajit-2\src" /I"..\..\Engine\xray-monolith\src\xrServerEntities" b12-vector-lua.cpp /Fe:b12-vector-lua.exe /link /LIBPATH:"..\..\Engine\xray-monolith\_build\_game\bin_dbg\x64\Release-AVX" luabind.lib lua51.lib
if errorlevel 1 exit /b 1
b12-vector-lua.exe
exit /b %ERRORLEVEL%



'@
[IO.File]::WriteAllText((Join-Path $out 'vector.cmd'),$commands,[Text.Encoding]::ASCII)
Push-Location $out
try { & cmd.exe /c vector.cmd; $result=$LASTEXITCODE } finally { Pop-Location }
exit $result
