"""Windows loopback check for the production UDP receive loop.

Run from an x64 Developer shell with clang-cl on PATH. The reset test
requires Windows to deliver ICMP port-unreachable errors on loopback.
"""
from pathlib import Path
import subprocess
import tempfile


def receive_block(source):
    start = source.index("static int network_ReadPacketsFromSocket( SOCKET &socket )\n{")
    start = source.index("#ifdef WIN32", start)
    return source[start:source.index("#else", start)] + "#endif\n"


fixture = r"""
#include <winsock2.h>
#include <cassert>
#include <cstdio>
#include <cstring>

static char g_ucHuffmanBuffer[32];
static int receive(SOCKET socket) {
    sockaddr socketFrom{};
    int socketFromLength = sizeof(socketFrom);
    int numBytes = 0;
    // PRODUCTION
    return numBytes;
}

static SOCKET bindLocal(sockaddr_in &addr) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(s != INVALID_SOCKET);
    addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    int len = sizeof(addr);
    assert(getsockname(s, reinterpret_cast<sockaddr *>(&addr), &len) == 0);
    u_long nonblocking = 1;
    assert(ioctlsocket(s, FIONBIO, &nonblocking) == 0);
    return s;
}

static void send(SOCKET s, sockaddr_in addr, int seq) {
    assert(sendto(s, reinterpret_cast<const char *>(&seq), sizeof(seq), 0,
                  reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == sizeof(seq));
}

int main() {
    WSADATA data;
    assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    sockaddr_in local, peer, closed;
    SOCKET receiver = bindLocal(local);
    SOCKET sender = bindLocal(peer);
    SOCKET unused = bindLocal(closed);
    closesocket(unused);
    int delayed = 0;
    for (int i = 0; i < 32; ++i) {
        // Queue a reset, then two valid datagrams from a different peer.
        send(receiver, closed, i);
        Sleep(10);
        send(sender, local, i);
        send(sender, local, i + 1);
        Sleep(5);
        for (int j = i; j <= i + 1; ++j) {
            int n = receive(receiver);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAECONNRESET) {
                ++delayed;
                n = receive(receiver);
            }
            assert(n == sizeof(j) && memcmp(&j, g_ucHuffmanBuffer, sizeof(j)) == 0);
        }
        assert(receive(receiver) == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK);
    }
    printf("First poll deferred after UDP reset: %d / 32, ordered datagrams: 64 / 64\n", delayed);
    assert(delayed == EXPECT_DELAYED);
    closesocket(receiver);
    closesocket(sender);
    WSACleanup();
}
"""

root = Path(__file__).resolve().parents[1]
baseline = subprocess.check_output(["git", "show", "8b70d67:src/network.cpp"], cwd=root, text=True)
current = (root / "src/network.cpp").read_text()
with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    for source, expected in [(baseline, 32), (current, 0)]:
        (folder / "reset.cpp").write_text(fixture.replace("// PRODUCTION", receive_block(source)))
        subprocess.run(["clang-cl", "/nologo", "/O2", "/std:c++latest", "/DWIN32",
                        f"/DEXPECT_DELAYED={expected}", "reset.cpp", "ws2_32.lib"], cwd=folder, check=True)
        subprocess.run([str(folder / "reset.exe")], cwd=folder, check=True)
