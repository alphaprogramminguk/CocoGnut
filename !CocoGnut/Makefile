# Makefile for project CocoGnut
# The cross-build uses the object list below. The native EasyGCC rules are
# archival only: they predate the replacement EasyNet and OpenSSL libraries.
# Generated on Wed,09 Oct 2002.17:56:24 by EasyGCC (0.1.3.1 [Beta 5] (31 Jan 2002))
# Contact: easygcc@melotech.co.uk

# Project objects:
objs =  o.bigfile o.charset o.namefont o.connection_lib o.download o.gnet_con_init o.gnet_hostcache \
	o.gnet_main o.gnet_route o.gui_list o.gui_main \
	o.gui_monitor o.gui_setup o.main o.poll_handler \
	o.search o.setup o.stats o.bg_file o.gwebcache \
        o.filestore o.upload o.transfer o.upgrade o.queryqueue \
	o.statesave o.timeout o.debug o.gnet_core o.security o.help \
	o.database o.qrp o.hashfuncs o.hash o.wire o.netstream o.uhc o.vendor \
	o.ranges o.tth o.thex o.pieces o.magnet o.magnetio o.bandwidth \
	o.options o.choices o.layout o.resultview o.details o.desktop o.diagnostics o.shares o.discovery o.peer_tls

# Compile options:
#linkopts	= -mlibscl Desk:^.o.Desk -o !RunImage
#linkopts	= -aif Desk:^.o.Desk -o !RunImage
warnopts	= -Wall -Wundef -Wmissing-prototypes -Wmissing-declarations -Wno-long-long
#warnopts	= --pedantic -Wall -Wundef -Wpointer-arith -Wcast-align -Wwrite-strings -Wstrict-prototypes -Wmissing-prototypes -Wmissing-declarations -Wnested-externs -Winline -Werror -Wno-unused -Wno-long-long -W -Wcast-qual -Wshadow -Werror

#############################################################################
#linkopts	= -mlibscl Desk:^.o.Desk -o !RunImage

# Release Compilation

compileropts	= -mpoke-function-name -O2 -munixlib -DNOT_FINAL_BUILD -Izlib: -mthrowback

linkopts	= DeskLib:o.DeskLib-norm EasyNet:o.EasyNet-344r3-O2 SQLite:.SQLiteLib-344r3-O2 zlib:zlib-344r3-O2

#compileropts	= -mpoke-function-name -O1 -munixlib -DNOT_FINAL_BUILD -Izlib: -mthrowback

# Development Compilation

#compileropts	= -mpoke-function-name -O0 -munixlib -DNOT_FINAL_BUILD -IUnixLib: -Izlib: -mthrowback

#linkopts	= DeskLib:^.270.!DeskLib.o.DeskLib EasyNet:o.EasyNet-344r3-O2 SQLite:.SQLiteLib-344r3-O2 zlib:zlib-344r3-O2

#		  C:o.stubsG
# C:o.libgcc-32

#linkopts	= ADFS::Queeg.$.Utilities.c.GCC.StubsG.Libraries.clib.o.StubsG Desk:^.o.Desk TCPIPLibs:o.socklib-32 \
#		  TCPIPLibs:o.inetlib-32 TCPIPLibs:o.unixlib-32 \
#		  EasyNet:o.EasyNet -o !RunImage

#############################################################################


# Project target:
#!RunImage:	$(objs)
#		drlink -rescan -aif -o !RunImage $(linkopts) $(objs)

!RunImage:	$(objs)
		gcc -o !RunImage $(linkopts) $(objs)

#!RunImage: $(objs)
#           $(linkopts) -o !RunImage $(objs)

#!RunImage:	$(objs)
#		drlink -aif -o !RunImage $(objs) Desk:^.o.Desk C:o.stubsg GCCbin:arm-riscos-aof.2_95_4.apcs26.unixlib.o.libgcc


# Static dependancies:
o.connection_lib:	c.connection_lib
		gcc $(compileropts) $(warnopts) -c -o connection_lib.o c.connection_lib

o.download:	c.download
		gcc $(compileropts) $(warnopts) -c -o download.o c.download

o.desktop:	c.desktop
		gcc $(compileropts) $(warnopts) -c -o desktop.o c.desktop

o.peer_tls:	c.peer_tls
		gcc $(compileropts) $(warnopts) -c -o peer_tls.o c.peer_tls

o.discovery:	c.discovery
		gcc $(compileropts) $(warnopts) -c -o discovery.o c.discovery

o.diagnostics:	c.diagnostics
		gcc $(compileropts) $(warnopts) -c -o diagnostics.o c.diagnostics

o.shares:	c.shares
		gcc $(compileropts) $(warnopts) -c -o shares.o c.shares

o.details:	c.details
		gcc $(compileropts) $(warnopts) -c -o details.o c.details

o.layout:	c.layout
		gcc $(compileropts) $(warnopts) -c -o layout.o c.layout

o.resultview:	c.resultview
		gcc $(compileropts) $(warnopts) -c -o resultview.o c.resultview

o.choices:	c.choices
		gcc $(compileropts) $(warnopts) -c -o choices.o c.choices

o.options:	c.options
		gcc $(compileropts) $(warnopts) -c -o options.o c.options

o.bandwidth:	c.bandwidth
		gcc $(compileropts) $(warnopts) -c -o bandwidth.o c.bandwidth

o.magnetio:	c.magnetio
		gcc $(compileropts) $(warnopts) -c -o magnetio.o c.magnetio

o.magnet:	c.magnet
		gcc $(compileropts) $(warnopts) -c -o magnet.o c.magnet

o.pieces:	c.pieces
		gcc $(compileropts) $(warnopts) -c -o pieces.o c.pieces

o.thex:		c.thex
		gcc $(compileropts) $(warnopts) -c -o thex.o c.thex

o.tth:		c.tth
		gcc $(compileropts) $(warnopts) -c -o tth.o c.tth

o.ranges:	c.ranges
		gcc $(compileropts) $(warnopts) -c -o ranges.o c.ranges

o.gnet_con_init:	c.gnet_con_init
		gcc $(compileropts) $(warnopts) -c -o gnet_con_init.o c.gnet_con_init

o.gnet_hostcache:	c.gnet_hostcache
		gcc $(compileropts) $(warnopts) -c -o gnet_hostcache.o c.gnet_hostcache

o.gnet_main:	c.gnet_main
		gcc $(compileropts) $(warnopts) -c -o gnet_main.o c.gnet_main

o.gnet_route:	c.gnet_route
		gcc $(compileropts) $(warnopts) -c -o gnet_route.o c.gnet_route

o.gui_list:	c.gui_list
		gcc $(compileropts) $(warnopts) -c -o gui_list.o c.gui_list

o.gui_main:	c.gui_main
		gcc $(compileropts) $(warnopts) -c -o gui_main.o c.gui_main

o.gui_monitor:	c.gui_monitor
		gcc $(compileropts) $(warnopts) -c -o gui_monitor.o c.gui_monitor

o.gui_setup:	c.gui_setup
		gcc $(compileropts) $(warnopts) -c -o gui_setup.o c.gui_setup

o.main:	c.main
		gcc $(compileropts) $(warnopts) -c -o main.o c.main

o.poll_handler:	c.poll_handler
		gcc $(compileropts) $(warnopts) -c -o poll_handler.o c.poll_handler

o.search:	c.search
		gcc $(compileropts) $(warnopts) -c -o search.o c.search

o.setup:	c.setup
		gcc $(compileropts) $(warnopts) -c -o setup.o c.setup

o.stats:	c.stats
		gcc $(compileropts) $(warnopts) -c -o stats.o c.stats

o.bg_file:	c.bg_file
		gcc $(compileropts) $(warnopts) -c -o bg_file.o c.bg_file

o.gwebcache:	c.gwebcache
		gcc $(compileropts) $(warnopts) -c -o gwebcache.o c.gwebcache

o.filestore:	c.filestore
		gcc $(compileropts) $(warnopts) -c -o filestore.o c.filestore

o.upload:	c.upload
		gcc $(compileropts) $(warnopts) -c -o upload.o c.upload

o.transfer:	c.transfer
		gcc $(compileropts) $(warnopts) -c -o transfer.o c.transfer

o.upgrade:	c.upgrade
		gcc $(compileropts) $(warnopts) -c -o upgrade.o c.upgrade

o.queryqueue:	c.queryqueue
		gcc $(compileropts) $(warnopts) -c -o queryqueue.o c.queryqueue

o.statesave:	c.statesave
		gcc $(compileropts) $(warnopts) -c -o statesave.o c.statesave

o.timeout:	c.timeout
		gcc $(compileropts) $(warnopts) -c -o timeout.o c.timeout

o.debug:	c.debug
		gcc $(compileropts) $(warnopts) -c -o debug.o c.debug

o.gnet_core:	c.gnet_core
		gcc $(compileropts) $(warnopts) -c -o gnet_core.o c.gnet_core

o.security:	c.security
		gcc $(compileropts) $(warnopts) -c -o security.o c.security

o.help:		c.help
		gcc $(compileropts) $(warnopts) -c -o help.o c.help

o.database:	c.database
		gcc $(compileropts) $(warnopts) -c -o database.o c.database

o.qrp:		c.qrp
		gcc $(compileropts) $(warnopts) -c -o qrp.o c.qrp

o.hashfuncs:		c.hashfuncs
		gcc $(compileropts) $(warnopts) -c -o hashfuncs.o c.hashfuncs

o.hash:		c.hash
		gcc $(compileropts) $(warnopts) -c -o hash.o c.hash

o.wire:		c.wire
		gcc $(compileropts) $(warnopts) -c -o wire.o c.wire

o.netstream:		c.netstream
		gcc $(compileropts) $(warnopts) -c -o netstream.o c.netstream

o.uhc:		c.uhc
		gcc $(compileropts) $(warnopts) -c -o uhc.o c.uhc

o.vendor:	c.vendor
		gcc $(compileropts) $(warnopts) -c -o vendor.o c.vendor

# Dynamic dependancies:
