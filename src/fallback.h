// Used when the system reports no usable IPv4 default gateway.
#ifndef FALLBACK_H
#define FALLBACK_H

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#endif

#define NEVERSSL "http://neverssl.com/"
#define PROBE_MS 1000
#define URL_SIZE sizeof "http://255.255.255.255/"
#define COUNT (sizeof common / sizeof *common)

// Common router addresses, most likely first.
static const unsigned char common[][4] = {
    {192, 168, 1, 1},   {192, 168, 1, 254}, {192, 168, 0, 1},   {192, 168, 0, 254},
    {10, 0, 0, 1},      {192, 168, 2, 1},   {192, 168, 8, 1},   {192, 168, 178, 1},
    {192, 168, 50, 1},  {192, 168, 100, 1}, {192, 168, 88, 1},  {192, 168, 31, 1},
    {192, 168, 86, 1},  {192, 168, 10, 1},  {192, 168, 3, 1},   {192, 168, 4, 1},
    {192, 168, 11, 1},  {192, 168, 15, 1},  {192, 168, 68, 1},  {10, 0, 0, 138},
    {10, 0, 1, 1},      {10, 1, 1, 1},      {10, 10, 10, 1},    {172, 16, 0, 1},
};

// ip holds four bytes in network order.
static const char *format_url(char *url, const unsigned char *ip) {
    const char *scheme = "http://";
    char *p = url;
    while (*scheme) *p++ = *scheme++;
    for (int i = 0; i < 4; ++i) {
        unsigned n = ip[i];
        if (n > 99) *p++ = (char)('0' + n / 100);
        if (n > 9) *p++ = (char)('0' + n / 10 % 10);
        *p++ = (char)('0' + n % 10);
        *p++ = i < 3 ? '.' : '/';
    }
    *p = 0;
    return url;
}

static struct sockaddr_in web_address(const unsigned char *ip) {
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(80)};
    unsigned char *out = (unsigned char *)&to.sin_addr;
    for (int i = 0; i < 4; ++i) out[i] = ip[i];
    return to;
}

// Connects to port 80 on every address at once. Returns the first to answer,
// preferring list order, or NULL if none does within PROBE_MS.
#ifdef _WIN32
static const unsigned char *probe(void) {
    static WSADATA data;
    SOCKET s[COUNT];
    const unsigned char *found = 0;
    unsigned open = 0;
    DWORD start = GetTickCount(), elapsed;
    if (WSAStartup(MAKEWORD(1, 1), &data)) return 0;
    for (unsigned i = 0; i < COUNT; ++i) {
        u_long on = 1;
        struct sockaddr_in to = web_address(common[i]);
        s[i] = socket(AF_INET, SOCK_STREAM, 0);
        if (s[i] == INVALID_SOCKET) continue;
        if (!ioctlsocket(s[i], FIONBIO, &on) &&
            (!connect(s[i], (struct sockaddr *)&to, sizeof to) ||
             WSAGetLastError() == WSAEWOULDBLOCK)) {
            ++open;
        } else {
            closesocket(s[i]);
            s[i] = INVALID_SOCKET;
        }
    }
    while (!found && open && (elapsed = GetTickCount() - start) < PROBE_MS) {
        struct timeval wait = {0, (long)(PROBE_MS - elapsed) * 1000 - 1};
        static fd_set ready, failed;
        ready.fd_count = failed.fd_count = 0;
        for (unsigned i = 0; i < COUNT; ++i)
            if (s[i] != INVALID_SOCKET) {
                ready.fd_array[ready.fd_count++] = s[i];
                failed.fd_array[failed.fd_count++] = s[i];
            }
        if (select(0, 0, &ready, &failed, &wait) <= 0) break;
        for (unsigned i = 0; i < COUNT && !found; ++i) {
            if (s[i] == INVALID_SOCKET) continue;
            for (unsigned j = 0; j < ready.fd_count; ++j)
                if (ready.fd_array[j] == s[i]) found = common[i];
            for (unsigned j = 0; j < failed.fd_count && !found; ++j)
                if (failed.fd_array[j] == s[i]) {
                    closesocket(s[i]);
                    s[i] = INVALID_SOCKET;
                    --open;
                    break;
                }
        }
    }
    for (unsigned i = 0; i < COUNT; ++i)
        if (s[i] != INVALID_SOCKET) closesocket(s[i]);
    WSACleanup();
    return found;
}
#else
static int now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int)(t.tv_sec % 1000000 * 1000 + t.tv_nsec / 1000000);
}

static const unsigned char *probe(void) {
    struct pollfd s[COUNT];
    const unsigned char *found = 0;
    unsigned open = 0;
    int start = now_ms(), left;
    for (unsigned i = 0; i < COUNT; ++i) {
        struct sockaddr_in to = web_address(common[i]);
        s[i] = (struct pollfd){.fd = socket(AF_INET, SOCK_STREAM, 0), .events = POLLOUT};
        if (s[i].fd < 0) continue;
        if (!fcntl(s[i].fd, F_SETFL, O_NONBLOCK) &&
            (!connect(s[i].fd, (struct sockaddr *)&to, sizeof to) || errno == EINPROGRESS)) {
            ++open;
        } else {
            close(s[i].fd);
            s[i].fd = -1;
        }
    }
    while (!found && open && (left = PROBE_MS - (now_ms() - start)) > 0) {
        int n = poll(s, COUNT, left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        for (unsigned i = 0; i < COUNT && !found; ++i) {
            int error = 0;
            socklen_t size = sizeof error;
            if (s[i].fd < 0 || !s[i].revents) continue;
            if (!getsockopt(s[i].fd, SOL_SOCKET, SO_ERROR, &error, &size) && !error) {
                found = common[i];
            } else {
                close(s[i].fd);
                s[i].fd = -1; // poll ignores negative descriptors
                --open;
            }
        }
    }
    for (unsigned i = 0; i < COUNT; ++i)
        if (s[i].fd >= 0) close(s[i].fd);
    return found;
}
#endif

static const char *fallback_url(char *url) {
    const unsigned char *ip = probe();
    return ip ? format_url(url, ip) : NEVERSSL;
}

#endif
