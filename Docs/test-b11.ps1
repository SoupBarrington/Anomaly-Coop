$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root '.graphify-build/b11-tests'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& 'C:\Program Files\Python310\python.exe' (Join-Path $PSScriptRoot 'tests/generate-b11-monster-gates.py')
if ($LASTEXITCODE -ne 0) { throw 'Monster gate coverage generation failed' }
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-registry.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-context.h') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-domains.h') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-life.h') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-snapshot.h') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-mirror-audit.h') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-life-hooks.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-offline-schedule.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-switch-hooks.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-switch-policy.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-stalker-gates.cpp') -Destination $out
$stalkerBodies = ''
$worldSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_world.cpp') -Raw
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-delete-gate.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-spawn-id.cpp') -Destination $out
$spawnIdSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/alife_simulator_script.cpp') -Raw
$spawnIdBody = [regex]::Match($spawnIdSource,'(?s)CSE_ALifeDynamicObject\* CALifeSimulator__create\(.*?\r?\n\}')
$spawnIdGate = [regex]::Match($worldSource,'(?s)bool coop_world_spawn_id_allowed\(.*?\r?\n\}')
if (-not $spawnIdBody.Success -or -not $spawnIdGate.Success) { throw 'Spawn-id native body missing' }
[IO.File]::WriteAllText((Join-Path $out 'b11-spawn-id-native.h'),$spawnIdGate.Value+"`r`n"+$spawnIdBody.Value,[Text.Encoding]::UTF8)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-personal-root-api.cpp') -Destination $out
$personalApi = [regex]::Match($worldSource,'(?s)CSE_Abstract\* coop_world_create_personal_container\(.*?\r?\n\}')
if (-not $personalApi.Success) { throw 'Personal root API missing' }
[IO.File]::WriteAllText((Join-Path $out 'b11-personal-root-api-native.h'),$personalApi.Value,[Text.Encoding]::UTF8)
$deleteBodies = ''
foreach ($name in @('coop_world_protected_subtree','coop_world_block_delete','coop_world_block_ownership','coop_world_block_attached_spawn','coop_world_protected_target','coop_world_block_hit','coop_world_block_state','coop_world_is_mirror_object','coop_world_block_local_state','coop_world_block_server_spawn','coop_world_block_ammo_transfer','coop_world_population_allowed','coop_world_block_root_spawn')) {
    $body = [regex]::Match($worldSource, '(?s)bool '+$name+'\(.*?\r?\n\}')
    if (-not $body.Success) { throw ('Native guard not found: '+$name) }
    $deleteBodies += $body.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-delete-native.h'), $deleteBodies, [Text.Encoding]::UTF8)
# Verify direct guards precede the first side effect in every protected entry.
foreach ($spec in @(
    @('Entity.cpp','void CEntity::KillEntity','coop_world_block_local_state(this)','//AVO:'),
    @('alife_combat_manager.cpp','void CALifeCombatManager::kill_entity','coop_world_block_state(l_tpALifeMonsterAbstract)','VERIFY('),
    @('script_game_object.cpp','void CScriptGameObject::SetHealth(','coop_world_block_local_state(&object())','CEntityAlive*'),
    @('script_game_object.cpp','void CScriptGameObject::ChangeHealth(','coop_world_block_local_state(&object())','CEntityAlive*'),
    @('script_game_object.cpp','void CScriptGameObject::SetPsyHealth(','coop_world_block_local_state(&object())','CEntityAlive*'),
    @('script_game_object.cpp','void CScriptGameObject::ChangePsyHealth(','coop_world_block_local_state(&object())','CEntityAlive*'),
    @('script_game_object.cpp','void CScriptGameObject::SetCondition(','coop_world_block_local_state(&object())','CInventoryItem*'),
    @('script_game_object3.cpp','void CScriptGameObject::set_health_restore_boost(','coop_world_block_local_state(&object())','CEntityAlive*'),
    @('script_game_object2.cpp','void CScriptGameObject::SetNpcPosition(','coop_world_block_local_state(&object())','CCustomMonster*'),
    @('script_game_object2.cpp','void CScriptGameObject::set_visual_name(','coop_world_block_local_state(&object())','strcmp('),
    @('script_game_object3.cpp','void CScriptGameObject::ForceSetPosition(','coop_world_block_local_state(&object())','CPhysicsShellHolder*'),
    @('script_game_object3.cpp','void CScriptGameObject::ForceSetRotation(','coop_world_block_local_state(&object())','CPhysicsShellHolder*'),
    @('script_game_object3.cpp','void CScriptGameObject::ForceSetAngle(','coop_world_block_local_state(&object())','CPhysicsShellHolder *'),
    @('script_game_object4.cpp','void CScriptGameObject::SetHealthEx(','coop_world_block_local_state(&object())','CEntity*')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $start = $source.IndexOf($spec[1]); if ($start -lt 0) { throw 'Direct state entry missing' }
    $body = $source.Substring($start)
    $guard = $body.IndexOf($spec[2]); $mutation = $body.IndexOf($spec[3])
    if ($guard -lt 0 -or $mutation -lt 0 -or $guard -ge $mutation) { throw ('State guard missing/late: '+$spec[1]) }
}
$transformBodies = ''
foreach ($spec in @(@('script_game_object2.cpp','SetNpcPosition','Fvector pos'),@('script_game_object2.cpp','set_visual_name','LPCSTR visual, bool bForce'),@('script_game_object3.cpp','ForceSetPosition','Fvector pos, bool enable'),@('script_game_object3.cpp','ForceSetRotation','Fvector rot, bool enable'),@('script_game_object3.cpp','ForceSetAngle','Fvector ang, bool bActivate'),@('script_game_object3.cpp','SetRemainingUses','u8 value'))) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $prefix = [regex]::Match($source,'(?s)void CScriptGameObject::'+$spec[1]+'\(.*?\{\s*if \(coop_world_block_local_state\(&object\(\)\)\) return;')
    if (-not $prefix.Success) { throw 'Transform native prefix missing' }
    $transformBodies += $prefix.Value+"`r`n ++transform_mutations;`r`n}`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-transform-native.h'),$transformBodies,[Text.Encoding]::UTF8)
$stateBodies = ''
foreach ($spec in @(@('script_game_object.cpp','SetHealth'),@('script_game_object.cpp','ChangeHealth'),@('script_game_object.cpp','SetPsyHealth'),@('script_game_object.cpp','ChangePsyHealth'),@('script_game_object.cpp','SetCondition'),@('script_game_object3.cpp','set_health_restore_boost'),@('script_game_object4.cpp','SetHealthEx'))) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $body = [regex]::Match($source,'(?s)void CScriptGameObject::'+$spec[1]+'\(.*?\r?\n\}')
    if (-not $body.Success) { throw 'State setter body missing' }
    $stateBodies += $body.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-state-setters-native.h'), $stateBodies, [Text.Encoding]::UTF8)
$eventSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/xrServer_process_event.cpp') -Raw
$stateGuard = [regex]::Match($eventSource, 'if \(\(type==GE_DIE.*?return;')
if (-not $stateGuard.Success -or $stateGuard.Index -ge $eventSource.IndexOf('receiver->OnEvent')) { throw 'Death preflight missing/late' }
[IO.File]::WriteAllText((Join-Path $out 'b11-state-event-native.h'), $stateGuard.Value, [Text.Encoding]::UTF8)
$eventGuard = [regex]::Match($eventSource, '(?s)// Begin coop ownership preflight\..*?// End coop ownership preflight\.')
if (-not $eventGuard.Success -or $eventGuard.Index -ge $eventSource.IndexOf('receiver->OnEvent')) { throw 'Ownership preflight missing or too late' }
[IO.File]::WriteAllText((Join-Path $out 'b11-ownership-event-native.h'), $eventGuard.Value, [Text.Encoding]::UTF8)
$ammoGuard = [regex]::Match($eventSource, '(?s)// Begin coop ammo transfer preflight\..*?// End coop ammo transfer preflight\.')
if (-not $ammoGuard.Success -or $ammoGuard.Index -ge $eventSource.IndexOf('receiver->OnEvent')) { throw 'Ammo preflight missing or too late' }
[IO.File]::WriteAllText((Join-Path $out 'b11-ammo-preflight-native.h'), $ammoGuard.Value, [Text.Encoding]::UTF8)
$ammoBody = [regex]::Match($eventSource, '(?s)case GE_TRANSFER_AMMO:.*?(?=case GE_HIT:)')
if (-not $ammoBody.Success) { throw 'Native ammo transfer case missing' }
[IO.File]::WriteAllText((Join-Path $out 'b11-ammo-transfer-native.h'), $ammoBody.Value, [Text.Encoding]::UTF8)
$delayedSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/game_sv_base.cpp') -Raw
$delayedBody = [regex]::Match($delayedSource, '(?s)case GAME_EVENT_ON_HIT:.*?(?=case GAME_EVENT_CREATE_CLIENT:)')
if (-not $delayedBody.Success) { throw 'Native delayed hit body missing' }
[IO.File]::WriteAllText((Join-Path $out 'b11-delayed-hit-native.h'), $delayedBody.Value, [Text.Encoding]::UTF8)
foreach ($spec in @(
    @('xrServer_process_event.cpp','if (type==GE_DESTROY && coop_world_block_delete(receiver)) return;','receiver->OnEvent'),
    @('xrServer_process_event_destroy.cpp','if (coop_world_block_delete(e_dest)) return;','while (!e_dest->children.empty())'),
    @('alife_simulator_base.cpp','if (coop_world_block_delete(abstract,&objects())) return;','unregister_object(object, alife_query)'),
    @('xrServer_process_event_ownership.cpp','if (coop_world_block_ownership(e_entity)) return;','game->OnTouch'),
    @('xrServer_process_event_reject.cpp','if (!clear_world && coop_world_block_ownership(e_entity)) return false;','game->OnDetach'),
    @('xrServer_process_event.cpp','if ((type==GE_HIT || type==GE_HIT_STATISTIC) && coop_world_block_hit(receiver)) return;','receiver->OnEvent'),
    @('game_sv_base.cpp','if (coop_world_block_hit(get_entity_from_eid(id_dest))) break;','OnHit(id_src, id_dest, tNetPacket)')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/' + $spec[0])) -Raw
    $guard = $source.IndexOf($spec[1]); $mutation = $source.IndexOf($spec[2])
    if ($guard -lt 0 -or $mutation -lt 0 -or $guard -ge $mutation) { throw ('Delete guard order regression: ' + $spec[0]) }
}
$serverSpawnSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/xrServer_process_spawn.cpp') -Raw
$freshGuard = [regex]::Match($serverSpawnSource,'(?s)// Begin coop fresh spawn preflight\..*?// End coop fresh spawn preflight\.')
if (-not $freshGuard.Success -or $freshGuard.Index -ge $serverSpawnSource.IndexOf('game->OnPreCreate') -or $freshGuard.Index -ge $serverSpawnSource.IndexOf('PerformIDgen')) { throw 'Fresh spawn preflight missing/late' }
[IO.File]::WriteAllText((Join-Path $out 'b11-server-spawn-native.h'),$freshGuard.Value,[Text.Encoding]::UTF8)
$spawnSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/alife_simulator_base.cpp') -Raw
$rootGuard = [regex]::Match($spawnSource, 'if \(coop_world_block_root_spawn\(objects\(\),parent_id,purpose,section\)\) return nullptr;')
if (-not $rootGuard.Success -or $rootGuard.Index -ge $spawnSource.IndexOf('F_entity_Create(section)')) { throw 'Root factory guard missing/late' }
[IO.File]::WriteAllText((Join-Path $out 'b11-root-factory-native.h'),$rootGuard.Value,[Text.Encoding]::UTF8)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-direct-clear.cpp') -Destination $out
$clearBodies = ''
foreach ($spec in @(@('xrServer_sls_clear.cpp','Perform_destroy'),@('xrServer_sls_clear.cpp','SLS_Clear'),@('xrServer_perform_transfer.cpp','Perform_reject'))) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $body = [regex]::Match($source,'(?s)void xrServer::'+$spec[1]+'\(.*?\r?\n\}')
    if(-not $body.Success){throw 'Native clear body missing'}
    $clearBodies += $body.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-direct-clear-native.h'),$clearBodies,[Text.Encoding]::UTF8)
$offlineBodies = ''
foreach ($spec in @(
    @('alife_dynamic_object.cpp','void CSE_ALifeDynamicObject::switch_offline\(\)','R_ASSERT\(m_bOnline\)','m_bOnline=false;'),
    @('alife_group_abstract.cpp','void CSE_ALifeGroupAbstract::switch_offline\(\)','CSE_ALifeDynamicObject\* object =','m_bOnline=false;'),
    @('alife_online_offline_group.cpp','void CSE_ALifeOnlineOfflineGroup::switch_offline\(\)','R_ASSERT\(m_bOnline\)','m_bOnline=false;'),
    @('alife_switch_manager.cpp','void CALifeSwitchManager::remove_online\(CSE_ALifeDynamicObject\* object, bool update_registries\)','xrCriticalSectionGuard','(void)update_registries;object->m_bOnline=false;')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $body = [regex]::Match($source,'(?s)'+$spec[1]+'\s*\{.*?(?='+$spec[2]+')')
    if(-not $body.Success -or -not $body.Value.Contains('coop_world_block_delete')){throw 'Offline preflight missing'}
    $offlineBodies += $body.Value+$spec[3]+"`r`n}`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-offline-preflight-native.h'),$offlineBodies,[Text.Encoding]::UTF8)
$rejectSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/xrServer_process_event_reject.cpp') -Raw
$rejectGuard = [regex]::Match($rejectSource,'if \(!clear_world && coop_world_block_ownership\(e_entity\)\) return false;')
if(-not $rejectGuard.Success){throw 'Clear reject guard missing'}
[IO.File]::WriteAllText((Join-Path $out 'b11-clear-reject-native.h'),$rejectGuard.Value,[Text.Encoding]::UTF8)
if ($spawnSource.IndexOf('if (coop_world_block_attached_spawn(objects(),parent_id)) return nullptr;') -lt 0 -or
    $spawnSource.IndexOf('if (coop_world_block_attached_spawn(objects(),parent_id)) return nullptr;') -ge $spawnSource.IndexOf('CSE_Abstract* abstract = F_entity_Create(section);')) { throw 'Spawn guard must precede allocation' }
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b11-mutation-audit.cpp') -Destination $out
$mutationBody = [regex]::Match($worldSource, '(?s)void coop_world_audit_mutation\(.*?\r?\n\}')
if (-not $mutationBody.Success) { throw 'Native mutation observer not found' }
[IO.File]::WriteAllText((Join-Path $out 'b11-mutation-native.h'), $mutationBody.Value, [Text.Encoding]::UTF8)
foreach ($signature in @('bool coop_world_block_stalker_ai\(', 'void coop_world_stalker_ran\(')) {
    $body = [regex]::Match($worldSource, '(?s)' + $signature + '.*?\r?\n\}')
    if (-not $body.Success) { throw ('Native stalker helper not found: ' + $signature) }
    $stalkerBodies += $body.Value + "`r`n"
}
foreach ($spec in @(
    @('ai/stalker/ai_stalker.cpp','void CAI_Stalker::UpdateCL\(\)'),
    @('ai/stalker/ai_stalker.cpp','void CAI_Stalker::shedule_Update\(u32 DT\)'),
    @('ai/stalker/ai_stalker.cpp','void CAI_Stalker::update_object_handler\(\)'),
    @('CustomMonster.cpp','void CCustomMonster::Exec_Visibility\(\)')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/' + $spec[0])) -Raw
    $body = [regex]::Match($source, '(?s)' + $spec[1] + '\s*\{.*?// End coop mirror gate\.')
    if (-not $body.Success) { throw ('Native stalker entry block not found: ' + $spec[1]) }
    $stalkerBodies += $body.Value + "`r`n ++simulation_calls;`r`n}`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-stalker-native-gates.h'), $stalkerBodies, [Text.Encoding]::UTF8)
$policySource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_world.cpp') -Raw
$policyBody = [regex]::Match($policySource, '(?s)bool coop_world_handle_switch\(.*?\r?\n\}')
if (-not $policyBody.Success) { throw 'Native switch policy not found' }
$personalBody = [regex]::Match($policySource, '(?s)bool coop_world_personal_root\(.*?\r?\n\}')
if (-not $personalBody.Success) { throw 'Personal root policy missing' }
[IO.File]::WriteAllText((Join-Path $out 'b11-switch-policy-native.h'), $personalBody.Value+"`r`n"+$policyBody.Value, [Text.Encoding]::UTF8)
$nativeBodies = ''
foreach ($spec in @(
    @('alife_update_manager.cpp', 'void CALifeUpdateManager::update_scheduled\(bool init_ef\)'),
    @('alife_object_registry.cpp', 'CALifeObjectRegistry::CALifeObjectRegistry\(LPCSTR section\)'),
    @('alife_object_registry.cpp', 'CALifeObjectRegistry::~CALifeObjectRegistry\(\)')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/' + $spec[0])) -Raw
    $match = [regex]::Match($source, '(?s)' + $spec[1] + '\s*\{.*?\r?\n\}')
    if (-not $match.Success) { throw ('Native test body not found: ' + $spec[1]) }
    $nativeBodies += $match.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-offline-native-bodies.h'), $nativeBodies, [Text.Encoding]::UTF8)
$switchBodies = ''
foreach ($spec in @(
    @('alife_update_manager.cpp', 'void CALifeUpdateManager::shedule_Update\(u32 dt\)'),
    @('alife_switch_manager.cpp', 'void CALifeSwitchManager::switch_object\(CSE_ALifeDynamicObject\* I\)')
)) {
    $source = Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/' + $spec[0])) -Raw
    $match = [regex]::Match($source, '(?s)' + $spec[1] + '\s*\{.*?\r?\n\}')
    if (-not $match.Success) { throw ('Native switch test body not found: ' + $spec[1]) }
    $switchBodies += $match.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b11-switch-native-bodies.h'), $switchBodies, [Text.Encoding]::UTF8)
$commands = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-registry.cpp /Fe:b11-tests.exe
if errorlevel 1 exit /b 1
b11-tests.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-life-hooks.cpp /Fe:b11-life-hooks.exe
if errorlevel 1 exit /b 1
b11-life-hooks.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /wd4100 /I"..\..\Engine\xray-monolith\src\xrGame" b11-offline-schedule.cpp /Fe:b11-offline-schedule.exe
if errorlevel 1 exit /b 1
b11-offline-schedule.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX b11-switch-hooks.cpp /Fe:b11-switch-hooks.exe
if errorlevel 1 exit /b 1
b11-switch-hooks.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-switch-policy.cpp /Fe:b11-switch-policy.exe
if errorlevel 1 exit /b 1
b11-switch-policy.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-stalker-gates.cpp /Fe:b11-stalker-gates.exe
if errorlevel 1 exit /b 1
b11-stalker-gates.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-monster-gates.cpp /Fe:b11-monster-gates.exe
if errorlevel 1 exit /b 1
b11-monster-gates.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-mutation-audit.cpp /Fe:b11-mutation-audit.exe
if errorlevel 1 exit /b 1
b11-mutation-audit.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-delete-gate.cpp /Fe:b11-delete-gate.exe
if errorlevel 1 exit /b 1
b11-delete-gate.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-personal-root-api.cpp /Fe:b11-personal-root-api.exe
if errorlevel 1 exit /b 1
b11-personal-root-api.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-spawn-id.cpp /Fe:b11-spawn-id.exe
if errorlevel 1 exit /b 1
b11-spawn-id.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b11-direct-clear.cpp /Fe:b11-direct-clear.exe
if errorlevel 1 exit /b 1
b11-direct-clear.exe
exit /b %ERRORLEVEL%
'@
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'), $commands, [Text.Encoding]::ASCII)
Push-Location $out
try {
    & cmd.exe /c run.cmd 2>&1 | Tee-Object -FilePath (Join-Path $PSScriptRoot 'b11-tests-last.txt')
    $result = $LASTEXITCODE
} finally { Pop-Location }
exit $result
