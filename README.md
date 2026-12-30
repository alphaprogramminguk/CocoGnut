# CocoGnut

A Gnutella file sharing client for the RISC OS desktop, originally released by
Alpha Programming in 2003-2005 and updated in 2026 for today's Gnutella network.

Version 2.0.0 is an alpha. It has been tested on RISC OS 5.30 in the RPCEmu
and QEMU emulators. It has also run on a Raspberry Pi 4's own processor, but in
a virtual machine under Linux. Nobody has yet reported trying it on a computer
that runs RISC OS directly.

## Running it

There is a zip archive ready to run under
[Releases](https://github.com/alphaprogramminguk/CocoGnut/releases). Open it on
RISC OS with SparkFS or something similar, so that the filetypes survive, and
copy the CocoGnut directory out of it.

CocoGnut starts with a 6 MiB Wimp slot. Leave memory free for UnixLib to grow
the slot as searches, connections and transfers need it. The slot can stay
larger until you quit. You need RISC OS 3.50 or later, SharedUnixLibrary,
CryptRandom and MimeMap (and CallASWI before RISC OS 3.70) in `!System`. To run
your own build, copy the resulting `!RunImage,ff8` into `!CocoGnut`, and copy
`!CocoGnut` to the RISC OS machine by a route that turns the `,xxx` suffixes
into filetypes. The manual is
in `!CocoGnut/Manual`, as a web page and as
[plain text](!CocoGnut/Manual/Text,fff).

## Building it

Use the cross-build below. The old native Makefile supplies the object list,
but its original EasyNet link rules no longer work.

On Linux, with Docker, Git, curl, GCC and GNU Make:

    bash cross/build.sh [work directory]

This downloads DeskLib, SQLite 2.8, zlib and OpenSSL 3.5.10 and builds with
GCCSDK GCC 4.7. The first build compiles OpenSSL from checksum-verified source
using the UnixLib patch and target in `cross/openssl`. It caches the static,
non-PIC libraries and headers in `openssl-3.5.10-static` in the work directory.
Remove that directory to rebuild them after changing the port or to pick up
the smaller build without unused OpenSSL error strings and source paths. The
result is `!RunImage,ff8` in the work directory, which is
`~/.cache/cocognut-build` unless you name another.

`python3 cross/package.py '!RunImage,ff8' CocoGnut.zip` puts a build and the
rest of the application into an archive that keeps the filetypes. Use the path
to your own `!RunImage,ff8`.

`bash cross/test.sh` runs the network tests on Linux with the host's OpenSSL 3
development files. Set `COCOGNUT_WORK` to the build directory if you changed it.

The sources are in Latin-1, not UTF-8. Please keep them that way.

## Licence

MIT, see `LICENSE`. The libraries built into the program have their own terms,
listed in `!CocoGnut/Licences`, which must go with any copy of the program.
