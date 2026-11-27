from pathlib import Path
import re, subprocess
root = Path(__file__).resolve().parents[2]
specs = {
    'sim_board.script': ['simulation_board:create_squad', 'simulation_board:create_squad_at_named_location'],
    'sim_squad_scripted.script': ['sim_squad_scripted:add_squad_member', 'sim_squad_scripted:create_npc', 'sim_squad_scripted:add_new_member_forced'],
    'sim_squad_bounty.script': ['try_spawn'],
    'tasks_measure.script': ['spawn_squad_dynamic'],
    'tasks_defense.script': ['barrier_defense_monolith_start', 'barrier_defense_zombie_start', 'xr_effects.barrier_defense_first_spawn', 'xr_effects.on_barrier_defense_squad_death'],
}
source = 'simulation_board={};sim_squad_scripted={};xr_effects={}\n'
calls = []
for name, signatures in specs.items():
    text = (root/'Docs/runtime/b11'/name).read_bytes().decode('latin1')
    for signature in signatures:
        match = re.search(r'function '+re.escape(signature)+r'\(.*?\nend', text, re.S)
        assert match, signature
        source += match[0] + '\n'
        calls.append(signature.replace(':', '.')+'()')
# No arguments or game globals: reaching any original body would fail or mutate state.
source += 'local checks=0\ncoop={population_allowed=function()checks=checks+1;return false end}\n'
source += '\n'.join(calls)
source += '\nif checks~='+str(len(calls))+' then error("source guard coverage") end\n'
source += 'io.write("PASS 11 actual Lua population sources: mirror refusal before game globals, callbacks and quest-state mutation\\n")\n'
out = root/'.graphify-build/b11-squad-sources.lua'
out.write_bytes(source.encode('latin1'))
subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'), str(out)], check=True)
