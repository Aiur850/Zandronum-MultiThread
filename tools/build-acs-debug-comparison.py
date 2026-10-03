"""Build an ACS-only A/B pair with identical benchmark preparation code.

Run from the existing x64 toolchain environment after a normal build.
The original object and normal executable are restored before returning.
"""
import json
import shutil
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
build = root/'build/cpp26'
entry = next(e for e in json.loads((build/'compile_commands.json').read_text())
             if e['file'].endswith('/p_acs.cpp'))
Path(entry['output']).touch()
subprocess.run(['ninja', '-d', 'keeprsp', 'zandronum.exe'], cwd=build, check=True)
link = subprocess.check_output(['ninja', '-t', 'commands', 'zandronum.exe'], cwd=build, text=True).splitlines()[-1]
current = (root/'src/p_acs.cpp').read_text()
baseline = subprocess.check_output(['git', 'show', '8aa1955:src/p_acs.cpp'], cwd=root, text=True)
try:
    for name, source in [('baseline', baseline), ('candidate', current)]:
        generated = build/('acs-debug-' + name + '.cpp')
        generated.write_text(source)
        command = entry['command'].rsplit(' -- ', 1)[0] + ' -- "' + str(generated) + '"'
        subprocess.run(command, cwd=build, shell=True, check=True)
        subprocess.run(link, cwd=build, shell=True, check=True)
        for extension in ('.exe', '.pdb'):
            shutil.copyfile(build/('zandronum'+extension), build/('acs-debug-'+name+extension))
finally:
    subprocess.run(entry['command'], cwd=build, shell=True, check=True)
    subprocess.run(link, cwd=build, shell=True, check=True)
