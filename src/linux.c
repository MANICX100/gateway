#include "fallback.h"

// Reads eight hex digits, or a decimal number when base is 10.
static unsigned number(const char **p, unsigned base) {
    unsigned n = 0;
    while (**p == ' ' || **p == '\t') ++*p;
    for (;; ++*p) {
        unsigned c = (unsigned char)**p, d = c - '0';
        if (d > 9) d = (c | 32) - 'a' + 10;
        if (d >= base) return n;
        n = n * base + d;
    }
}

// Lowest-metric IPv4 default route with a next hop. 0 if there is none.
static unsigned default_gateway(void) {
    static char table[65536]; // the kernel lists default routes first
    size_t size = 0;
    ssize_t n;
    unsigned best = 0, best_metric = ~0u;
    int fd = open("/proc/net/route", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    while (size < sizeof table - 1 && (n = read(fd, table + size, sizeof table - 1 - size)) > 0)
        size += (size_t)n;
    close(fd);
    // Iface Destination Gateway Flags RefCnt Use Metric Mask ...
    for (const char *p = table; *p;) {
        while (*p && *p != '\n') ++p;
        if (*p) ++p;
        while (*p && *p != '\t' && *p != '\n') ++p;
        if (*p != '\t') continue;
        unsigned destination = number(&p, 16), gateway = number(&p, 16), flags = number(&p, 16);
        number(&p, 10);
        number(&p, 10);
        unsigned metric = number(&p, 10), mask = number(&p, 16);
        // RTF_UP and RTF_GATEWAY without RTF_REJECT
        if (!destination && !mask && gateway && (flags & 0x203) == 3 &&
            (!best || metric < best_metric)) {
            best = gateway;
            best_metric = metric;
        }
    }
    return best;
}

int main(void) {
    char buffer[URL_SIZE];
    unsigned gateway = default_gateway(); // already in network order in memory
    char *url = (char *)(gateway ? format_url(buffer, (unsigned char *)&gateway)
                                 : fallback_url(buffer));
    execlp("xdg-open", "xdg-open", url, (char *)0);
    execlp("gio", "gio", "open", url, (char *)0);
    execlp("sensible-browser", "sensible-browser", url, (char *)0);
    execlp("x-www-browser", "x-www-browser", url, (char *)0);
    execlp("wslview", "wslview", url, (char *)0);
    return 1;
}
