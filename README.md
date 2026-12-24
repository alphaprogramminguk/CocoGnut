# CocoGnut

A Gnutella file sharing client for the RISC OS desktop, originally released by
Alpha Programming in 2003-2005 and updated in 2026 for today's Gnutella network.

Version 2.0.0 is an alpha. It has been tested on RISC OS 5.30 in the RPCEmu
emulator, but not yet on real hardware such as a Raspberry Pi.

## Running it

CocoGnut needs RISC OS 3.50 or later, with SharedUnixLibrary, CryptRandom and
MimeMap (and CallASWI before RISC OS 3.70) in `!System`. Build it, copy the
resulting `!RunImage,ff8` into `!CocoGnut`, and copy `!CocoGnut` to the RISC OS
machine by a route that turns the `,xxx` suffixes into filetypes. The manual is
in `!CocoGnut/Manual`.

## Building it

On Linux, with Docker, git and curl:

    bash cross/build.sh [work directory]

This downloads DeskLib, SQLite 2.8 and zlib and builds with GCCSDK GCC 4.7. The
result is `!RunImage,ff8` in the work directory, which is
`~/.cache/cocognut-build` unless you name another.

`bash cross/test.sh` runs the tests of the network code on Linux.

The sources are in Latin-1, not UTF-8. Please keep them that way.

## Licence

MIT, see `LICENSE`. The libraries built into the program have their own terms,
listed in `!CocoGnut/Licences`, which must go with any copy of the program.
