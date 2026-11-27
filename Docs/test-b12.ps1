$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root '.graphify-build/b12-tests'
New-Item -ItemType Directory -Path $out -Force | Out-Null
$gatherSource=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'runtime/b12/xr_gather_items.script') -Raw
$gather=[regex]::Match($gatherSource,'(?ms)^function gather_item\(npc\).*?^end\b')
if(!$gather.Success){throw 'NPC gather action missing'}
$gatherTest=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-gather-medkit.lua') -Raw
$gatherPath=Join-Path $out 'b12-gather-medkit.lua'
[IO.File]::WriteAllText($gatherPath,$gatherTest.Replace('-- GATHER_FUNCTION',$gather.Value),[Text.UTF8Encoding]::new($false))
& (Join-Path $root 'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe') $gatherPath
if($LASTEXITCODE){throw 'NPC gather regression failed'}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-journal.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-checkpoint.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-bundle.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-medkit.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-pose-budget.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-baseline.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-capture-boundary.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-save-callback.cpp') -Destination $out
$world = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_world.cpp') -Raw
# Regression: authority topology must survive the temporary snapshot table cleanup.
$published=[regex]::Match($world,'if\s*\(ok\)\s*\{\s*parent_catalog=capture_ids;')
if(!$published.Success){throw 'Validated parent catalog publication missing'}
$publish=$published.Index
$sealAt=$world.IndexOf('if (ok) ok=coop_world_seal_bundle(pair,basename);')
$clearAt=$world.IndexOf('capture_domains.clear(); capture_ids.clear();',$publish)
if($publish -le $sealAt -or $clearAt -le $publish){throw 'Parent catalog publication/cleanup ordering changed'}

$seal=[regex]::Match($world,'(?s)bool coop_world_seal_bundle\(.*?\r?\n\}')
if(!$seal.Success){throw 'Native bundle seal missing'}
$export=[regex]::Match($world,'(?s)bool coop_world_export_bundle\(.*?\r?\n\}')
if(!$export.Success){throw 'Native bundle export missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-bundle-native.h'),$seal.Value+"`r`n"+$export.Value,[Text.Encoding]::UTF8)
$item = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/eatable_item.cpp') -Raw
$binderSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/script_binder.cpp') -Raw
$callbackNative=''
foreach($spec in @(@($world,'void coop_world_capture_callback_failed'),@($binderSource,'void CScriptBinder::save'),@($binderSource,'BOOL CScriptBinder::net_SaveRelevant'))) {
    $body=[regex]::Match($spec[0],'(?s)'+$spec[1]+'\(.*?\r?\n\}')
    if(!$body.Success){throw 'Save callback native entry missing'}
    $callbackNative+=$body.Value+"`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b12-save-callback-native.h'),$callbackNative,[Text.Encoding]::UTF8)
$health=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/EntityCondition.cpp') -Raw
$healthHeader=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/EntityCondition.h') -Raw
$healthBase=[regex]::Match($healthHeader,'(?s)class CEntityConditionSimple\s*\{.*?\r?\n\};')
$healthCtor=[regex]::Match($health,'(?s)CEntityConditionSimple::CEntityConditionSimple\(\).*?\r?\n\}')
$healthDtor=[regex]::Match($health,'(?s)CEntityConditionSimple::~CEntityConditionSimple\(\).*?\r?\n\}')
$healthSet=[regex]::Match($health,'(?s)void CEntityCondition::SetHealth\(.*?\r?\n\}')
if(!$healthBase.Success -or !$healthCtor.Success -or !$healthDtor.Success -or !$healthSet.Success){throw 'Health native body missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-health-base-native.h'),$healthBase.Value+"`r`n"+$healthCtor.Value+"`r`n"+$healthDtor.Value,[Text.Encoding]::UTF8)
$capture = [regex]::Match($world,'(?s)void coop_world_committed_medkit_uses\(.*?\r?\n\}')
$setter = [regex]::Match($item,'(?s)void CEatableItem::SetRemainingUses\(.*?\r?\n\}')
$tail = [regex]::Match($item,'(?s)// If uses 255, then skip the decrement for infinite usages.*?\r?\n\}')
if (!$capture.Success -or !$setter.Success -or !$tail.Success) { throw 'Medkit native entry missing' }
$lifecycle = ''
foreach($signature in @('CoopLifeRemoval coop_world_prepare_life_removal','void coop_world_registered_life','void coop_world_removed_life','CoopParentChange coop_world_prepare_parent_change','bool coop_world_queue_parent_event','void coop_world_committed_parent_change','void coop_world_committed_dog_health','void coop_world_sample_poses','bool coop_world_read_selected_state','bool coop_world_read_loaded_state','CoopRuntimeReady coop_world_prepare_runtime_ready','void coop_world_queue_runtime_ready','CoopParentRuntime coop_world_begin_parent_runtime','void coop_world_capture_parents','void coop_world_finish_parent_runtime','static bool waiting_for_squad_location','void coop_world_capture_ready')) {
    $body = [regex]::Match($world,'(?s)'+$signature+'\(.*?\r?\n\}')
    if (!$body.Success) { throw 'Lifecycle observer missing' }
    $lifecycle += $body.Value + "`r`n"
}
$deathBody=[regex]::Match($world,'(?s)void coop_world_committed_dog_death\(.*?\r?\n\}')
if(!$deathBody.Success){throw 'Native death observer missing'}
$lifecycle += $deathBody.Value + "`r`n"
foreach($signature in @('static bool read_stalker_vitals','void coop_world_capture_state_write','bool coop_world_capture_writes_active','void coop_world_capture_address_write','void coop_world_capture_local_write','bool coop_world_begin_capture_fields','void coop_world_capture_fields_after_export','void coop_world_check_capture_fields')) {
    $body=[regex]::Match($world,'(?s)'+$signature+'\(.*?\r?\n\}')
    if(!$body.Success){throw 'Capture fields native body missing'}
    $lifecycle += $body.Value + "`r`n"
}
$deathSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/ai/monsters/basemonster/base_monster.cpp') -Raw
$die=[regex]::Match($deathSource,'(?s)void CBaseMonster::Die\(.*?\r?\n\}').Value
$prepare=$die.IndexOf('coop_world_prepare_runtime_ready(this)')
$finalize=$die.IndexOf('StateMan->critical_finalize()')
$base=$die.IndexOf('inherited::Die(who)')
$controlled=$die.IndexOf('m_controlled->on_die()')
$commit=$die.IndexOf('coop_world_committed_dog_death(death)')
if($prepare -lt 0 -or $finalize -le $prepare -or $base -le $finalize -or $controlled -le $base -or $commit -le $controlled){throw 'Death callback observation ordering changed'}
$conditionSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/inventory_item.cpp') -Raw
foreach($spec in @(@($world,'void coop_world_committed_medkit_condition'),@($conditionSource,'void CInventoryItem::SetCondition'),@($conditionSource,'void CInventoryItem::ChangeCondition'))) {
    $body=[regex]::Match($spec[0],'(?s)'+$spec[1]+'\(.*?\r?\n\}')
    if(!$body.Success){throw 'Native condition observer missing'}
    $lifecycle += $body.Value + "`r`n"
}
$trader = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/alife_trader_abstract.cpp') -Raw
$serverItem = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_Objects_ALife_Items_script.cpp') -Raw
foreach($signature in @('float get_condition_script','void set_condition_script')) {
    $body=[regex]::Match($serverItem,'(?s)'+$signature+'\(.*?\r?\n\}')
    if(!$body.Success){throw 'Server condition export missing'}
    $lifecycle += $body.Value + "`r`n"
}
foreach($name in @('attach','detach')) {
    $body=[regex]::Match($trader,'(?s)void CSE_ALifeDynamicObject::'+$name+'\(.*?\r?\n\}')
    if (!$body.Success) { throw 'Native ALife parent operation missing' }
    $lifecycle += $body.Value + "`r`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b12-medkit-native.h'),$lifecycle+$healthSet.Value+"`r`n"+$capture.Value+"`r`n"+$setter.Value+"`r`nbool CEatableItem::consume_tail() {`r`n"+$tail.Value,[Text.Encoding]::UTF8)
# Verify the actual online call sites bracket callbacks and publish only after
# both parent/children writes, inside the accepted operation's branch.
foreach($spec in @(
    @('xrServer_process_event_ownership.cpp','if (game->OnTouch','e_entity->ID_Parent = id_parent;','e_parent->children.push_back(id_entity);'),
    @('xrServer_process_event_reject.cpp','game->OnDetach','e_entity->ID_Parent = 0xffff;','C.erase(c);')
)) {
    $source=Get-Content -LiteralPath (Join-Path $root ('Engine/xray-monolith/src/xrGame/'+$spec[0])) -Raw
    $guard=$source.IndexOf('coop_world_block_ownership(')
    $prepare=$source.IndexOf('coop_world_prepare_parent_change(e_entity)')
    $callback=$source.IndexOf($spec[1]);$parent=$source.IndexOf($spec[2]);$children=$source.IndexOf($spec[3])
    $call=if($spec[0] -eq 'xrServer_process_event_reject.cpp'){'coop_world_committed_parent_change(parent_change, destroying)'}else{'coop_world_committed_parent_change(parent_change)'}
    $commit=$source.IndexOf($call)
    $broadcast=$source.IndexOf('SendBroadcast(')
    if($guard -lt 0 -or $prepare -le $guard -or $callback -le $prepare -or $parent -le $callback -or $children -le $parent -or $commit -le $children -or $broadcast -le $commit) { throw 'Online parent capture ordering changed' }
}
$spawnSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/Level_network_spawn.cpp') -Raw
$spawn=$spawnSource.IndexOf('if (0 == O || (!O->net_Spawn(E)))')
$success=$spawnSource.IndexOf("`telse",$spawn)
$prepare=$spawnSource.IndexOf('coop_world_prepare_runtime_ready(')
$callback=$spawnSource.IndexOf('client_spawn_manager().callback(O)')
$ownership=$spawnSource.IndexOf('cl_Process_Event(E->ID_Parent, GE_OWNERSHIP_TAKE, GEN)')
$after=$spawnSource.IndexOf('callback(GameObject::eNetSpawnAfter)')
$queue=$spawnSource.IndexOf('coop_world_queue_runtime_ready(ready)')
if($spawn -lt 0 -or $success -le $spawn -or $prepare -le $success -or $callback -le $prepare -or $ownership -le $callback -or $after -le $ownership -or $queue -le $after) { throw 'Runtime-ready spawn ordering changed' }
$sessionSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_session.cpp') -Raw
if($sessionSource.IndexOf('coop_world_capture_ready();') -lt 0 -or $sessionSource.IndexOf('coop_world_capture_ready();') -gt $sessionSource.IndexOf('coop_world_sample_poses();')) { throw 'Runtime-ready tick ordering changed' }
$snapshot=[regex]::Match($world,'(?s)bool coop_world_snapshot\(.*?\r?\n\}').Value
$storage=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/alife_storage_manager.cpp') -Raw
foreach($phase in @(@('funct1((LPCSTR)m_save_name);','coop_world_check_capture_fields("before_save")'),@('funct2((LPCSTR)m_save_name);','coop_world_check_capture_fields("after_save")'))) {
    if($storage.IndexOf($phase[0]) -lt 0 -or $storage.IndexOf($phase[1]) -le $storage.IndexOf($phase[0])){throw 'Storage field check ordering changed'}
}
$prepareSave=[regex]::Match($storage,'(?s)void CALifeStorageManager::prepare_objects_for_save\(.*?\r?\n\}').Value
if($prepareSave.IndexOf('coop_world_capture_fields_after_export()') -le $prepareSave.IndexOf('Level().ClientSend()') -or $prepareSave.IndexOf('Level().ClientSave()') -le $prepareSave.IndexOf('coop_world_capture_fields_after_export()') -or $snapshot.IndexOf('coop_world_check_capture_fields("save_return")') -lt $snapshot.IndexOf('ai().alife()).save(packet)')){throw 'Save field sampling order changed'}
$nested=$snapshot.IndexOf('if (capture_registry) return false;')
$clear=$snapshot.IndexOf('pair.clear();')
$ready=$snapshot.IndexOf('coop_world_capture_ready();')
$boundary=$snapshot.IndexOf('const coop_world::CaptureBoundary boundary')
$physicsSource = Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrPhysics/PHWorld.cpp') -Raw
foreach ($entry in 'Step','StepTouch') {
    $pattern = 'void CPHWorld::' + $entry + '\(\)\s*\{\s*const PhysicsStepRevision::Pass pass\(physics_passes\);'
    if ($physicsSource -notmatch $pattern) { throw "Physics pass tracking missing at entry to $entry" }
}
$save=$snapshot.IndexOf('ai().alife()).save(packet)')
$verify=$snapshot.IndexOf('boundary.unchanged(')
$baseline=$snapshot.IndexOf('coop_world::build_captured_baseline(')
$required=$snapshot.IndexOf('ok=ok && selected_baseline_valid;')
$sealPosition=$snapshot.IndexOf('if (ok) ok=coop_world_seal_bundle(pair,basename);')
$publish=$snapshot.IndexOf('if (ok) xr_strcpy(pair.basename, basename);')
$reject=$snapshot.IndexOf('else pair.clear();')
if($nested -lt 0 -or $clear -le $nested -or $ready -le $clear -or $boundary -le $ready -or $save -le $boundary -or $verify -le $save -or $baseline -le $verify -or $required -le $baseline -or $publish -le $required -or $reject -le $publish) { throw 'Snapshot boundary/publish ordering changed' }
if($sealPosition -le $required -or $sealPosition -ge $publish){throw 'Bundle must gate snapshot publication'}
foreach($name in @('bool coop_world_journal_begin','void coop_world_journal_end','bool coop_world_snapshot')) {
    $body=[regex]::Match($world,'(?s)'+$name+'\(.*?\r?\n\}').Value
    if(!$body.Contains('selected_bundle={};selected_bundle_bytes={};selected_bundle_valid=false;')){throw 'Bundle reset missing'}
}
# Read-only load diagnostics must run after bindings and before WorldLoaded.
$session=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/coop_session.cpp') -Raw
$ready=$session.IndexOf('} else if (coop_world_ready())')
$binding=$session.IndexOf('if (!coop_world_bindings_ready())',$ready)
$compare=$session.IndexOf('coop_world_compare_loaded(g_world_scope,g_bundle.baseline)',$ready)
$apply=$session.IndexOf('if (!coop_world_apply_loaded_scalars(g_world_scope,g_bundle.baseline))',$ready)
$poseApply=$session.IndexOf('if (!coop_world_apply_loaded_poses(g_world_scope,g_bundle.baseline))',$ready)
$loaded=$session.IndexOf('WORLD_LOADED',$ready)
if($ready -lt 0 -or $binding -le $ready -or $compare -le $binding -or $apply -le $compare -or $poseApply -le $apply -or $loaded -le $poseApply){throw 'Load comparison ordering changed'}
Write-Output 'PASS load comparison after bindings before WorldLoaded'


Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-native-roundtrip.cpp') -Destination $out
$entity=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/Entity.cpp') -Raw
$server=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrServerEntities/xrServer_Objects_ALife_Monsters.cpp') -Raw
$monster=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/ai/monsters/basemonster/base_monster_net.cpp') -Raw
$runtimeClock=[regex]::Match($entity,'(?s)void CEntity::set_death_time\(\).*?\r?\n\}')
$serverClock=[regex]::Match($server,'(?s)void CSE_ALifeCreatureAbstract::on_death\(.*?\r?\n\}')
$netExport=[regex]::Match($monster,'(?s)void CBaseMonster::net_Export\(.*?\r?\n\}')
$spawn=[regex]::Match($entity,'(?s)BOOL CEntity::net_Spawn\(.*?\r?\n\}').Value
$loadClock=[regex]::Match($spawn,'(?s)if \(!g_Alive\(\)\)\s*\{.*?\}')
if(!$runtimeClock.Success -or !$serverClock.Success -or !$netExport.Success -or !$loadClock.Success){throw 'Native roundtrip extraction failed'}
[IO.File]::WriteAllText((Join-Path $out 'b12-native-roundtrip-extracted.h'),$runtimeClock.Value+"`n"+$serverClock.Value+"`n"+$netExport.Value+"`nvoid CEntity::restore(CSE_ALifeCreatureAbstract* E) {`n"+$loadClock.Value+"`n}",[Text.Encoding]::UTF8)

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-initial-scalars.cpp') -Destination $out
$loadedReader=[regex]::Match($world,'(?s)bool coop_world_read_loaded_state\(.*?\r?\n\}')
$scalarWriter=[regex]::Match($world,'(?s)struct CoopInitialScalarAccess \{.*?\r?\n\};')
$scalarApply=[regex]::Match($world,'(?s)bool coop_world_apply_loaded_scalars\(.*?\r?\n\}')
if(!$loadedReader.Success -or !$scalarWriter.Success -or !$scalarApply.Success){throw 'Scalar import extraction failed'}
[IO.File]::WriteAllText((Join-Path $out 'b12-initial-scalars-native.h'),$loadedReader.Value+"`n"+$scalarWriter.Value+"`n"+$scalarApply.Value,[Text.Encoding]::UTF8)

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-initial-poses.cpp') -Destination $out
$attachedNav=[regex]::Match($world,'(?s)bool coop_world_restore_attached_navigation\(.*?\r?\n\}')
if(!$attachedNav.Success){throw 'Attached navigation restore missing'}
$poseMatrix=[regex]::Match($world,'(?s)Fmatrix coop_pose_matrix\(.*?\r?\n\}')
$poseArray=[regex]::Match($world,'(?s)std::array<float,12> coop_pose_array\(.*?\r?\n\}')
$planApply=[regex]::Match($world,'(?s)bool coop_world_apply_selected_plan\(.*?\r?\n\}')
if(!$planApply.Success){throw 'Selected plan writer missing'}
$replayApply=[regex]::Match($world,'(?s)bool coop_world_apply_tail\(.*?\r?\n\}')
if(!$replayApply.Success){throw 'Replay apply extraction missing'}
$poseRestore=[regex]::Match($world,'(?s)bool coop_world_apply_loaded_poses\(.*?\r?\n\}')
if(!$poseMatrix.Success -or !$poseArray.Success -or !$poseRestore.Success){throw 'Pose restore extraction failed'}
[IO.File]::WriteAllText((Join-Path $out 'b12-initial-poses-native.h'),$loadedReader.Value+"`n"+$attachedNav.Value+"`n"+$scalarWriter.Value+"`n"+$scalarApply.Value+"`n"+$replayApply.Value+"`n"+$planApply.Value+"`n"+$poseMatrix.Value+"`n"+$poseArray.Value+"`n"+$poseRestore.Value,[Text.Encoding]::UTF8)

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-bootstrap-tail.cpp') -Destination $out
$tailNative=''
foreach($name in @('bool coop_world_bootstrap_tail_begin','bool coop_world_bootstrap_tail_ok','void coop_world_bootstrap_tail_release','bool coop_world_export_tail','bool coop_world_tail_sent','bool coop_world_tail_ack')) {
    $method=[regex]::Match($world,'(?s)'+$name+'\(.*?\r?\n\}')
    if(!$method.Success){throw 'Bootstrap tail method missing'}
    $tailNative+=$method.Value+"`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b12-bootstrap-tail-native.h'),$tailNative,[Text.Encoding]::UTF8)
$endJournal=[regex]::Match($world,'(?s)void coop_world_journal_end\(.*?\r?\n\}').Value
if($endJournal.IndexOf('coop_world_bootstrap_tail_release()') -lt 0 -or $endJournal.IndexOf('coop_world_bootstrap_tail_release()') -gt $endJournal.IndexOf('authority_journal.end()')){throw 'Tail must release before journal end'}
$cleanup=[regex]::Match($world,'(?s)void coop_world_cleanup\(.*?\r?\n\}').Value
if($cleanup.Contains('bootstrap_tail')){throw 'Temporary world files must not release bootstrap tail'}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-journal-transfer.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-selected-replay.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-journal-window.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-window-replay.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-window-native.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-root-writer.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-packet-load.cpp') -Destination $out
$packetHeader=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrCore/net_utils.h') -Raw
$construct=[regex]::Match($packetHeader,'(?s)void construct\(const void\* data, unsigned size\).*?\r?\n\s*\}')
$packetLoad=[regex]::Match($world,'NET_Packet packet;packet\.(?:construct|w)\(bytes\.data\(\),unsigned\(bytes\.size\(\)\)\);packet\.r_pos=0;')
if(!$construct.Success -or !$packetLoad.Success){throw 'Native packet load seam missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-packet-construct-native.h'),$construct.Value,[Text.Encoding]::UTF8)
[IO.File]::WriteAllText((Join-Path $out 'b12-packet-load-native.h'),$packetLoad.Value,[Text.Encoding]::UTF8)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-root-removal.cpp') -Destination $out
$rootRemoval=''
foreach($name in @('static bool coop_world_in_ruck','static void coop_world_detach_ruck','static bool coop_world_storage','static bool coop_world_stored','static void coop_world_detach_item','static CGameObject\* coop_world_removal_owner','bool coop_world_queue_root_removals','int coop_world_finish_root_removals')) {
    $method=[regex]::Match($world,'(?s)'+$name+'\(.*?\r?\n\}')
    if(!$method.Success){throw 'Deferred removal method missing'}
    $rootRemoval+=$method.Value+"`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b12-root-removal-native.h'),$rootRemoval,[Text.Encoding]::UTF8)
$rootWriter=[regex]::Match($world,'(?s)bool coop_world_apply_root_spawn_plan\(.*?\r?\n\}')
if(!$rootWriter.Success){throw 'Root spawn writer missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-root-writer-native.h'),$rootWriter.Value,[Text.Encoding]::UTF8)
$windowNative=''
foreach($name in @('bool coop_world_window_begin','bool coop_world_window_ok','void coop_world_window_release','bool coop_world_window_changed','bool coop_world_window_sent','bool coop_world_window_ack','bool coop_world_export_window')) {
    $method=[regex]::Match($world,'(?s)'+$name+'\(.*?\r?\n\}')
    if(!$method.Success){throw 'Window runtime method missing'}
    $windowNative+=$method.Value+"`n"
}
[IO.File]::WriteAllText((Join-Path $out 'b12-window-native.h'),$windowNative,[Text.Encoding]::UTF8)
if($endJournal.IndexOf('coop_world_window_release()') -lt 0 -or $endJournal.IndexOf('coop_world_window_release()') -gt $endJournal.IndexOf('authority_journal.end()')){throw 'Window must release before journal end'}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-death-plan.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-mirror-death.cpp') -Destination $out
$monster=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/ai/monsters/basemonster/base_monster.cpp') -Raw
$deathAccess=[regex]::Match($monster,'(?s)struct CoopMirrorDeathAccess \{.*?\r?\n\};')
$deathEntry=[regex]::Match($monster,'(?s)bool coop_mirror_dog_death\(.*?\r?\n\}')
if(!$deathAccess.Success -or !$deathEntry.Success){throw 'Death helper extraction failed'}
if($deathAccess.Value -match 'eDeath|u_EventSend|RELATION_REGISTRY|::Die\('){throw 'Authoritative death effects must not run on mirror'}
[IO.File]::WriteAllText((Join-Path $out 'b12-mirror-death-native.h'),$deathAccess.Value+"`n"+$deathEntry.Value,[Text.Encoding]::UTF8)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-parent-plan.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-parent-event.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-import-id.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-selected-spawn.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-server-insert.cpp') -Destination $out
$serverText=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrGame/xrServer.cpp') -Raw
$insertBody=[regex]::Match($serverText,'(?s)bool xrServer::InsertBoundMirrorEntity\(.*?\r?\n\}')
if(!$insertBody.Success){throw 'Bound mirror insertion missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-server-insert-native.h'),$insertBody.Value)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-mirror-registration.cpp') -Destination $out
$registration=Get-Content (Join-Path $root 'Engine/xray-monolith/src/xrGame/alife_simulator_base2.cpp') -Raw
$body=[regex]::Match($registration,'(?s)bool CALifeSimulatorBase::register_mirror_root\(.*?\r?\n\}')
if(!$body.Success){throw 'Mirror registration missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-mirror-registration-native.h'),$body.Value)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-parent-runtime.cpp') -Destination $out
$itemLevel=[regex]::Match($world,'(?s)static bool coop_world_sync_item_level\(.*?\r?\n\}')
if(!$itemLevel.Success){throw 'Mirror item level update missing'}
$ruckMethods=''
foreach($name in @('static bool coop_world_in_ruck','static void coop_world_detach_ruck','static bool coop_world_storage','static bool coop_world_stored','static void coop_world_detach_item')) {
    $method=[regex]::Match($world,'(?s)'+$name+'\(.*?\r?\n\}')
    if(!$method.Success){throw 'Mirror ruck method missing'}
    $ruckMethods+=$method.Value+"`n"
}
$parentRuntime=[regex]::Match($world,'(?s)bool coop_world_parent_runtime\(.*?\r?\n\}')
if(!$parentRuntime.Success){throw 'Parent runtime missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-parent-runtime-native.h'),$poseMatrix.Value+"`n"+$poseArray.Value+"`n"+$itemLevel.Value+"`n"+$ruckMethods+$parentRuntime.Value,[Text.Encoding]::UTF8)

Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-parent-queue.cpp') -Destination $out
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests/b12-parent-dispatch.cpp') -Destination $out
$levelSource=Get-Content -LiteralPath (Join-Path $root 'Engine/xray-monolith/src/xrGame/Level.cpp') -Raw
$dispatch=[regex]::Match($levelSource,'(?s)void CLevel::cl_Process_Event\(.*?\r?\n\}')
if(!$dispatch.Success){throw 'Level native dispatch missing'}
[IO.File]::WriteAllText((Join-Path $out 'b12-parent-dispatch-native.h'),$dispatch.Value,[Text.Encoding]::UTF8)
$commands = @'
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-journal.cpp /Fe:b12-journal.exe
if errorlevel 1 exit /b 1
b12-journal.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-checkpoint.cpp /Fe:b12-checkpoint.exe
if errorlevel 1 exit /b 1
b12-checkpoint.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-bundle.cpp /Fe:b12-bundle.exe
if errorlevel 1 exit /b 1
b12-bundle.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /wd4389 /I"..\..\Engine\xray-monolith\src\xrGame" b12-medkit.cpp /Fe:b12-medkit.exe
if errorlevel 1 exit /b 1
b12-medkit.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-pose-budget.cpp /Fe:b12-pose-budget.exe
if errorlevel 1 exit /b 1
b12-pose-budget.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-baseline.cpp /Fe:b12-baseline.exe
if errorlevel 1 exit /b 1
b12-baseline.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-capture-boundary.cpp /Fe:b12-capture-boundary.exe
if errorlevel 1 exit /b 1
b12-capture-boundary.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX b12-save-callback.cpp /Fe:b12-save-callback.exe
if errorlevel 1 exit /b 1
b12-save-callback.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX b12-native-roundtrip.cpp /Fe:b12-native-roundtrip.exe
if errorlevel 1 exit /b 1
b12-native-roundtrip.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-initial-scalars.cpp /Fe:b12-initial-scalars.exe
if errorlevel 1 exit /b 1
b12-initial-scalars.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-initial-poses.cpp /Fe:b12-initial-poses.exe
if errorlevel 1 exit /b 1
b12-initial-poses.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-bootstrap-tail.cpp /Fe:b12-bootstrap-tail.exe
if errorlevel 1 exit /b 1
b12-bootstrap-tail.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-journal-transfer.cpp /Fe:b12-journal-transfer.exe
if errorlevel 1 exit /b 1
b12-journal-transfer.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-selected-replay.cpp /Fe:b12-selected-replay.exe
if errorlevel 1 exit /b 1
b12-selected-replay.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-journal-window.cpp /Fe:b12-journal-window.exe
if errorlevel 1 exit /b 1
b12-journal-window.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-window-replay.cpp /Fe:b12-window-replay.exe
if errorlevel 1 exit /b 1
b12-window-replay.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-window-native.cpp /Fe:b12-window-native.exe
if errorlevel 1 exit /b 1
b12-window-native.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-root-writer.cpp /Fe:b12-root-writer.exe
if errorlevel 1 exit /b 1
b12-root-writer.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX b12-packet-load.cpp /Fe:b12-packet-load.exe
if errorlevel 1 exit /b 1
b12-packet-load.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-root-removal.cpp /Fe:b12-root-removal.exe
if errorlevel 1 exit /b 1
b12-root-removal.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-death-plan.cpp /Fe:b12-death-plan.exe
if errorlevel 1 exit /b 1
b12-death-plan.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-mirror-death.cpp /Fe:b12-mirror-death.exe
if errorlevel 1 exit /b 1
b12-mirror-death.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-parent-plan.cpp /Fe:b12-parent-plan.exe
if errorlevel 1 exit /b 1
b12-parent-plan.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /WX b12-mirror-registration.cpp /Fe:b12-mirror-registration.exe
if errorlevel 1 exit /b 1
b12-mirror-registration.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /I"..\..\Engine\xray-monolith\src\xrGame" b12-import-id.cpp /Fe:b12-import-id.exe
if errorlevel 1 exit /b 1
b12-import-id.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /W4 /WX b12-server-insert.cpp /Fe:b12-server-insert.exe
if errorlevel 1 exit /b 1
b12-server-insert.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-selected-spawn.cpp /Fe:b12-selected-spawn.exe
if errorlevel 1 exit /b 1
b12-selected-spawn.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-parent-event.cpp /Fe:b12-parent-event.exe
if errorlevel 1 exit /b 1
b12-parent-event.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-parent-runtime.cpp /Fe:b12-parent-runtime.exe
if errorlevel 1 exit /b 1
b12-parent-runtime.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-parent-queue.cpp /Fe:b12-parent-queue.exe
if errorlevel 1 exit /b 1
b12-parent-queue.exe
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /W4 /WX /I"..\..\Engine\xray-monolith\src\xrGame" b12-parent-dispatch.cpp /Fe:b12-parent-dispatch.exe
if errorlevel 1 exit /b 1
b12-parent-dispatch.exe
exit /b %ERRORLEVEL%
'@
[IO.File]::WriteAllText((Join-Path $out 'run.cmd'), $commands, [Text.Encoding]::ASCII)
Push-Location $out
try {
    & cmd.exe /c run.cmd 2>&1 | Tee-Object -FilePath (Join-Path $PSScriptRoot 'b12-tests-last.txt')
    $result = $LASTEXITCODE
} finally { Pop-Location }
exit $result

