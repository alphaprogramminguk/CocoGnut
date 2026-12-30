"""package.py RUNIMAGE OUT.zip: make the ready-to-run archive.

Filetypes go in the Acorn extra field, which SparkFS and the RISC OS port of
Info-ZIP both read. Run it from the top of a Git checkout."""
import re, struct, subprocess, sys, zipfile

image, out = sys.argv[1:]
skip = re.compile(r'!CocoGnut/([ch]/|Makefile$)')
stamp = int(subprocess.check_output(['git', 'log', '-1', '--format=%ct']))
when = subprocess.check_output(
    ['git', 'log', '-1', '--format=%cd', '--date=format-local:%Y %m %d %H %M %S'],
    env={'TZ': 'UTC', 'PATH': '/usr/bin:/bin'}, text=True)
when = tuple(map(int, when.split()))
clock = (stamp + 2208988800) * 100  # centiseconds since 1900

def add(z, name, data, filetype):
    info = zipfile.ZipInfo(name, when)
    info.create_system = 13  # Acorn RISC OS
    load = 0xfff00000 | filetype << 8 | clock >> 32
    info.extra = struct.pack('<HH4sIIII', 0x4341, 20, b'ARC0', load,
                             clock & 0xffffffff, 3, 0)
    info.compress_type = zipfile.ZIP_DEFLATED if data else zipfile.ZIP_STORED
    z.writestr(info, data)

files = subprocess.check_output(['git', 'ls-files', '-z', '!CocoGnut'], text=True)
files = [(f, f) for f in files.split('\0') if f and not skip.match(f)]
files += [('!CocoGnut/!RunImage,ff8', image), ('Licence', 'LICENSE'),
          ('ReadMe', 'cross/ReadMe')]
made = set()
with zipfile.ZipFile(out, 'w') as z:
    for name, path in sorted(files):
        name, _, kind = ('CocoGnut/' + name).partition(',')
        parts = name.split('/')
        for n in range(1, len(parts)):
            folder = '/'.join(parts[:n]) + '/'
            if folder not in made:
                made.add(folder)
                add(z, folder, b'', 0xffd)
        with open(path, 'rb') as f:
            add(z, name, f.read(), int(kind or 'fff', 16))
