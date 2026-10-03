"""Build diagnostic-only audio fixtures from compile_commands.json on Windows.

Run after a normal build, from a VS x64 environment. Ninja and CMake must be on
PATH. Production source is never edited; the final object/executable is restored
with its original compile command. Diagnostic copies are not delivery binaries.
"""
import json
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
build = root / 'build/cpp26'
entry = next(e for e in json.loads((build / 'compile_commands.json').read_text())
             if e['file'].endswith('/s_sound.cpp'))
Path(entry['output']).touch()
subprocess.run(['ninja', '-d', 'keeprsp', 'zandronum.exe'], cwd=build, check=True)
link = subprocess.check_output(['ninja', '-t', 'commands', 'zandronum.exe'], cwd=build, text=True).splitlines()[-1]
hook = '''
    // Diagnostic fixture only: startup wait thinkers are destroyed by map load.
    static bool soundTestStarted = false;
    if (!soundTestStarted && gamestate == GS_LEVEL && level.time > 70)
    {
        const char *script = Args->CheckValue("-sound-index-test");
        if (script != NULL)
        {
            soundTestStarted = true;
            C_ExecFile(script);
        }
    }
'''
try:
    for name, source in [('indexed', (root / 'src/s_sound.cpp').read_text()),
                         ('baseline', subprocess.check_output(['git', 'show', '6809250:src/s_sound.cpp'], cwd=root, text=True))]:
        signature = 'void S_UpdateSounds (AActor *listenactor)\n{'
        assert source.count(signature) == 1
        source = '#define SOUND_INDEX_VALIDATE\n#include "m_argv.h"\n' + source.replace(signature, signature + hook)
        generated = build / ('sound-fixture-' + name + '.cpp')
        generated.write_text(source)
        # Only replace the final source argument, preserving all compiler flags.
        command = entry['command'].rsplit(' -- ', 1)[0] + ' -- "' + str(generated) + '"'
        subprocess.run(command, cwd=build, shell=True, check=True)
        subprocess.run(link, cwd=build, shell=True, check=True)
        shutil.copyfile(build / 'zandronum.exe', build / ('sound-fixture-' + name + '.exe'))
        shutil.copyfile(build / 'zandronum.pdb', build / ('sound-fixture-' + name + '.pdb'))
finally:
    subprocess.run(entry['command'], cwd=build, shell=True, check=True)
    subprocess.run(link, cwd=build, shell=True, check=True)
