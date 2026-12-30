#include "fallback.h"
#include <iphlpapi.h>
#include <objbase.h>
#include <shellapi.h>

// Lowest-metric IPv4 default route with a next hop. 0 if there is none.
static DWORD default_gateway(void) {
    static union {
        MIB_IPFORWARDTABLE table;
        char bytes[262144];
    } routes;
    ULONG size = sizeof routes;
    DWORD best = 0, best_metric = 0;
    if (GetIpForwardTable(&routes.table, &size, FALSE)) return 0;
    for (DWORD i = 0; i < routes.table.dwNumEntries; ++i) {
        const MIB_IPFORWARDROW *r = &routes.table.table[i];
        // On-link routes name the local address as next hop, so require indirect.
        if (!r->dwForwardDest && !r->dwForwardMask && r->dwForwardNextHop &&
            r->dwForwardType == MIB_IPROUTE_TYPE_INDIRECT &&
            (!best || r->dwForwardMetric1 < best_metric)) {
            best = r->dwForwardNextHop;
            best_metric = r->dwForwardMetric1;
        }
    }
    return best;
}

// Entry point without a C runtime.
void start(void) {
    static char buffer[URL_SIZE];
    static SHELLEXECUTEINFOA open;
    DWORD gateway = default_gateway(); // already in network order in memory
    open.cbSize = sizeof open;
    open.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    open.lpVerb = "open";
    open.lpFile = gateway ? format_url(buffer, (unsigned char *)&gateway) : fallback_url(buffer);
    open.nShow = SW_SHOWNORMAL;
    HRESULT com = CoInitialize(0); // shell handlers may use COM
    BOOL ok = ShellExecuteExA(&open);
    if (SUCCEEDED(com)) CoUninitialize();
    ExitProcess(!ok);
}
