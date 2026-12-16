// Exercise the real LDN framing without registering guest SDK entry points.
#include "hle.h"
#include <assert.h>
#undef HLE_FUNC
#define HLE_FUNC(sym, fn) static void fn(Cpu *c)
#include "net/ldn.c"

const char *g_port_version;

static void exchange(int tx, int rx, uint8_t type, int offset) {
    uint8_t payload[8 + NETINFO_SIZE] = {0}, buf[MAX_FRAME], received;
    PortVer v = port_ver();
    assert(frame_send(tx, type, payload, offset, &v, sizeof v));
    int n = frame_recv(rx, &received, buf);
    assert(received == type && n == offset + 32);
    assert(!memcmp(buf + offset, "MXV1", 4));
    char peer[32];
    bool warn;
    peer_ver(buf, n, offset, peer, sizeof peer);
    assert(!strcmp(peer, "0.11.1"));
    assert(versions_match(ldn_version(), peer, &warn) && !warn);
    peer_ver(buf, n - 1, offset, peer, sizeof peer);
    assert(!versions_match(ldn_version(), peer, &warn));
}

int main(void) {
    int fd[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd));
    // These exact build labels used to disagree after truncation to 27 bytes.
    g_port_version = "ipad-first-boot-20261215-5-ge471042";
    exchange(fd[0], fd[1], F_HELLO, sizeof(Hello));
    g_port_version = "ipad-first-boot-20261215";
    exchange(fd[1], fd[0], F_WELCOME, 8 + NETINFO_SIZE);
    exchange(fd[1], fd[0], F_REFUSE, 4);
    bool warn;
    assert(!versions_match(ldn_version(), "0.11.0", &warn));
    assert(versions_match(ldn_version(), "0.11.1-2-gabc123", &warn) && warn);
    close(fd[0]);
    close(fd[1]);
    puts("test-ldn-compat: OK");
}
