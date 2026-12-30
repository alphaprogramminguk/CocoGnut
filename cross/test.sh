#!/bin/bash
# Tests of the parts that do not need RISC OS, on this machine, under the
# address and undefined behaviour sanitisers. Usage: test.sh [fuzz rounds]
# Uses the zlib source that build.sh downloads.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
app="$here/../!CocoGnut"
zlib=${COCOGNUT_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/cocognut-build}/zlib
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for n in charset wire netstream tth thex ranges pieces magnet options bandwidth resultview bg_file; do
  ln -s "$app/c/$n" "$work/$n.c"
  ln -s "$app/h/$n" "$work/$n.h"
done
for n in bigfile connection_lib peer_tls; do
  ln -s "$app/h/$n" "$work/$n.h"
done
ln -s "$zlib/zlib.h" "$work/zlib:zlib.h"
ln -s "$here/EasyNet/EasyNet.h" "$work/EasyNet:EasyNet.h"
(cd "$work" && gcc -O2 -w -DHAVE_UNISTD_H -c "$zlib"/*.c)
flags=(-std=gnu89 -g -O1 -funsigned-char -Wall -Wextra -Wno-comment
       "-fsanitize=address,undefined" -fno-sanitize-recover=all)
python3 "$here/manual-text.py" "$app/Manual/index.html,faf" | cmp - "$app/Manual/Text,fff"
gcc "${flags[@]}" -I"$work" "$here/test_tth.c" "$work/tth.c" -o "$work/test_tth"
"$work/test_tth"
gcc "${flags[@]}" -I"$work" "$here/test_thex.c" "$work"/{thex,tth}.c -o "$work/test_thex"
"$work/test_thex"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_magnet.c" "$work"/{magnet,wire}.c "$work"/*.o -o "$work/test_magnet"
"$work/test_magnet"
sed -En '/^#define SEARCH_ENTRIES /p; /^static (icon_handle barIcon|char pending\[|int pendingCount)/p; /^(static )?(void|int) (magnetStartup|magnetShutdown|acceptURI)\(/,/^}/p' "$app/h/cocognut" "$app/c/magnetio" > "$work/magnetio-code.h"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_magnetio.c" "$work"/{magnet,wire}.c "$work"/*.o -o "$work/test_magnetio"
"$work/test_magnetio"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_wire.c" "$work"/{charset,wire,netstream}.c "$work"/*.o -o "$work/test_wire"
"$work/test_wire" "$@"
sed -En '/^#define (MAX_LINE |MAX_GNETS |MAX_ULTRAPEERS |PRIORITY_GNETS |SEARCH_ENTRIES |STATUS_|BINARY_|GNET_|ULTRAPEER |LEGACY |LEAF |ICON_(GNUTELLANET|DOWNLOADS|UPLOADS) )/p; /^struct (gnet|gnet_capabilities)$/,/^ *};/p' "$app/h/cocognut" > "$work/gnet-types.h"
sed -En '/^enum \{ TLS_DRAIN/p; /^(static )?(void|int) (sendFail|sendInit|gnetHandshakeSuccessful|sendOK|newConnection|cazEgg|notImplemented|httpHasWord|httpVersionHeader|analyseHTTPHeader|firstLine|gnetHeader|gnetHeadersFinished|processHeader|stillConnected|lostConnection|pollLine|roomForPeer|pollUpgrade|connectionPoll|allowIncoming|decodeLine|sendQueued|sendData|sendMessage|getHostname)\(/,/^}/p' "$app"/c/{gnet_con_init,gnet_main} > "$work/gnet-code.h"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_gnet_tls.c" "$work"/{wire,netstream}.c "$work"/*.o -o "$work/test_gnet_tls"
"$work/test_gnet_tls"
sed -En '/^#define DESCRIPTOR_QRP /p; /^struct qrp$/,/^ *};/p' "$app/h/cocognut" > "$work/qrp-types.h"
cat "$app/h/qrp" > "$work/qrp-code.h"
sed '/^#include/d' "$app/c/qrp" >> "$work/qrp-code.h"
sed -En '/^#define QRP_FRAGMENT /p; /^void sendQRPTable\(/,/^}/p' "$app/c/gnet_route" >> "$work/qrp-code.h"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_qrp.c" "$work"/{charset,wire}.c "$work"/*.o -o "$work/test_qrp"
"$work/test_qrp"
for n in bandwidth options resultview; do
  gcc "${flags[@]}" -I"$work" "$here/test_$n.c" "$work/$n.c" -o "$work/test_$n"
  "$work/test_$n"
done
# Exercise the real polling loops with deterministic sockets and a fake clock.
sed -En '/^#define (MAX_LINE |MAX_DOWNLOADS |STATUS_|BINARY_|ICON_(GNUTELLANET|DOWNLOADS|UPLOADS) )/p; /^struct (download|upload)$/,/^ *};/p' "$app/h/cocognut" > "$work/poll-types.h"
sed -En '/^#define READS_PER_POLL/p; /^(static )?(void|int) (timeoutSet|timeoutReset|timeoutCheck|addDownload|downloadRestore|downloadStart|downloadInitial|downloadSchedule|downloadSlots|chooseHosts|retryPiece|repairPiece|badReply|downloadHeader|downloadHeadersReceived|transferStatusNow|transferConnectionPoll|transferSendData|uploadPoll)\(/,/^}/p' "$app"/c/{timeout,download,transfer,upload} > "$work/poll-code.h"
sed -En '/^#define (UPLOAD_BUFFER |FORCE_UPLOADCLEAR)/p' "$app/h/cocognut" > "$work/upload-code.h"
sed -En '/^#define READS_PER_POLL/p; /^(static )?(void|int) (timeoutSet|timeoutReset|timeoutCheck|transferStatusNow|transferConnectionPoll|transferSendData|uploadPoll|uploadCloseConnection|uploadHeadersReceived|uploadConnectedSocket|uploadFillBuffer)\(/,/^}/p' "$app"/c/{timeout,transfer,upload} >> "$work/upload-code.h"
for n in poll ranges upload; do
  gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_$n.c" "$work"/{ranges,bandwidth,wire,pieces,thex,tth}.c "$work"/*.o -o "$work/test_$n"
  "$work/test_$n"
done
sed -En '/^#define MAX_FILESIZE /p; /^  struct fileHash$/,/^ *};/p' "$app/h/cocognut" > "$work/hash-types.h"
sed -En '/^#define HASH_/p; /^void (hashStart|hashPoll)\(/,/^}/p' "$app/c/hash" > "$work/hash-code.h"
sed -En '/^void (pollDesktop|desktopProgress)\(/,/^}/p' "$app"/c/{poll_handler,desktop} > "$work/desktop-code.h"
sed -n '/^int downloadCheckPoll(/,/^}/p' "$app/c/download" > "$work/check-code.h"
sed -En '/^enum \{ FETCH_TREE/p; /^(static )?(void|int) (downloadFinished|downloadExtent|downloadReady|downloadSlots|chooseHosts|startSingle|rangeStatus|releaseSockets|discardTree|startData|downloadPreparePoll|repairPiece|retryPiece|downloadStart|matchSource|downloadOffer|downloadInitial|addDownload|downloadFile|downloadRestore|downloadPause|downloadResume|decrementDownloads|downloadFlipPosition|transferCompleted|downloadDecodeBinary|setTransferRetryTime|downloadCloseConnection|clearDownload|transferPartLost|transferLost|badReply|requestFile|downloadConnectedSocket|downloadNextPart|downloadReplyReceived|downloadHeader|downloadHeadersReceived|transferStatusNow|transferConnectionPoll|transferSendData|httpHasWord|analyseHTTPHeader)\(/,/^}/p; /^#define READS_PER_POLL/p' "$app"/c/{gnet_con_init,download,transfer} > "$work/partial-code.h"
gcc "${flags[@]}" -I"$work" -I"$zlib" "$here/test_partial.c" "$work"/{ranges,bandwidth,wire,thex,tth}.c "$work"/*.o -o "$work/test_partial"
"$work/test_partial"
sed -En '/^#define (ICON_STATISTICS |ICON_STATS_|IN |OUT |DESCRIPTOR_|NONDESCRIPTOR_)/p; /^struct stats(_gnet|_core)?$/,/^ *};/p' "$app/h/cocognut" > "$work/stats-types.h"
sed -En '/^void (shortenedStringFromInt|sizeText)\(/,/^}/p' "$app/c/connection_lib" > "$work/size-code.h"
sed '/^#include/d' "$app/c/stats" > "$work/stats-code.h"
python3 - "$app/Templates,fec" > "$work/stats-icons.h" <<'EOF'
import struct, sys
d = open(sys.argv[1], 'rb').read()
at = 16
while not d[at + 12:].startswith(b'stats\r'):
    at += 24
w = struct.unpack_from('<I', d, at)[0]
assert struct.unpack_from('<I', d, w + 84)[0] == 53
for i in range(53):
    print('{%d, %d, %d, %d},' % struct.unpack_from('<4i', d, w + 88 + 32 * i))
EOF
sed -En '/^#define (ICON_MONITOR |MONITOR_)/p; /^struct monitor$/,/^ *};/p' "$app/h/cocognut" > "$work/monitor-types.h"
sed -En '/^static int pending;/p; /^void monitor(Init|Resize|NewEntry|Tick)\(/,/^}/p' "$app/c/gui_monitor" > "$work/monitor-code.h"
sed -En '/^#define FILESTORE_DIR_BUFFER/p; /^(static )?(void|int) filestore(ScanDir|ScanAll|Inside|IsShared|Overlaps|Changed|Share|Rescan|Unshare)\(/,/^}/p; /^struct file \*filestoreFileInfo\(/,/^}/p' "$app/c/filestore" > "$work/filestore-code.h"
sed -En '/^#define OVERSCAN /p; /^(static )?int (clamp|layoutSearchRows|getFirstSearch|updateSearchIcons)\(.*\)$/,/^}/p; /^static void refreshHits\(/,/^}/p' "$app"/c/{layout,gui_list,search} > "$work/hits-code.h"
for n in layout hits bg_file diagnostics peer_tls hash desktop check stats monitor filestore; do
  gcc "${flags[@]}" -I"$work" "$here/test_$n.c" -o "$work/test_$n"
  "$work/test_$n"
done
sed -En '/^#define (MAX_DOWNLOADS |MAX_FILESIZE )/p' "$app/h/cocognut" > "$work/state-limits.h"
sed -En '/^#include <errno.h>/,/^ *\/\/ SEARCH STATES/p' "$app/c/statesave" > "$work/state-code.h"
sed -En '/^(char hexCharToHex|int hexStringToString|void stringToHexString|void getHostname)\(/,/^}/p' "$app"/c/{connection_lib,gnet_main} > "$work/state-helpers.h"
for n in statesave discovery; do
  gcc "${flags[@]}" -ffunction-sections -Wl,--gc-sections -I"$work" -I"$zlib" "$here/test_$n.c" "$work"/{ranges,bandwidth,wire,magnet}.c "$work"/*.o -o "$work/test_$n"
  "$work/test_$n"
done
ssl=(-lssl -lcrypto)
if [[ -n ${OPENSSL_TEST_INCLUDE:-} ]]; then
  ssl=(-I"$OPENSSL_TEST_INCLUDE" -l:libssl.so.3 -l:libcrypto.so.3)
fi
gcc "${flags[@]}" -I"$here/EasyNet" "$here/EasyNet/test.c" "$here/EasyNet/EasyNet.c" "${ssl[@]}" -o "$work/test_net"
"$work/test_net"
