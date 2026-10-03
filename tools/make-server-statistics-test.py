"""Extract packet accounting bodies and verify counters independently of UI refresh."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
old = subprocess.check_output(['git', 'show', '8eee306:src/sv_main.cpp'], cwd=root, text=True)
new = (root / 'src/sv_main.cpp').read_text()
source = r'''
#include <cstdint>
#include <cassert>
#include <iostream>
using ULONG=uint32_t;
using QWORD=uint64_t;
using LONG=int32_t;
QWORD g_qwTotalOutboundDataTransferred, g_qwTotalInboundDataTransferred;
LONG g_lCurrentOutboundDataTransfer, g_lCurrentInboundDataTransfer;
unsigned refreshes;
void SERVERCONSOLE_UpdateStatistics() { ++refreshes; }
'''
for label, version in [('Old', old), ('New', new)]:
    for direction in ('Outbound', 'Inbound'):
        name = 'SERVER_STATISTIC_AddTo' + direction + 'DataTransfer'
        start = version.index('void ' + name + '(')
        end = version.index('\n}', start) + 2
        source += version[start:end].replace(name, label + direction) + '\n'
source += r'''
int main() {
    QWORD expectedOut=0, expectedIn=0;
    for(unsigned i=0;i<10000;++i) {
        const ULONG out=(i*73)%8192, in=(i*17)%4096;
        OldOutbound(out); OldInbound(in);
        expectedOut+=out; expectedIn+=in;
    }
    assert(refreshes==20000);
    assert(g_qwTotalOutboundDataTransferred==expectedOut && g_lCurrentOutboundDataTransfer==expectedOut);
    assert(g_qwTotalInboundDataTransferred==expectedIn && g_lCurrentInboundDataTransfer==expectedIn);
    g_qwTotalOutboundDataTransferred=g_qwTotalInboundDataTransferred=0;
    g_lCurrentOutboundDataTransfer=g_lCurrentInboundDataTransfer=0;
    refreshes=0;
    for(unsigned i=0;i<10000;++i) {
        NewOutbound((i*73)%8192); NewInbound((i*17)%4096);
    }
    assert(refreshes==0);
    assert(g_qwTotalOutboundDataTransferred==expectedOut && g_lCurrentOutboundDataTransfer==expectedOut);
    assert(g_qwTotalInboundDataTransferred==expectedIn && g_lCurrentInboundDataTransfer==expectedIn);
    SERVERCONSOLE_UpdateStatistics();
    assert(refreshes==1);
    std::cout << "20,000 packet-accounting updates: identical counters, zero per-packet refreshes.\n";
}
'''
(root / 'build/server-statistics-test.cpp').write_text(source)
