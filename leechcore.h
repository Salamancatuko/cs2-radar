// leechcore.h — minimal stub for building cs2dma_c.
//
// vmmdll.h starts with `#include "leechcore.h"` but this project only uses
// the VMMDLL_* API surface (vmm.dll), which does not reference any LCF*
// symbols from the real leechcore.h. This stub satisfies the include so
// vmmdll.h can be used directly (per 開發.md P1 item) without pulling in
// the full LeechCore header set.
#ifndef __LEECHCORE_H__
#define __LEECHCORE_H__

#ifdef __cplusplus
extern "C" {
#endif

/* LeechCore CPU type placeholder — unused by vmm.dll declarations in
 * vmmdll.h, defined only to keep the stub forward-compatible. */
typedef enum tdLCFCPUID {
    LCFCPUID_UNKNOWN = 0,
    LCFCPUID_X86     = 1,
    LCFCPUID_X64     = 2,
    LCFCPUID_ARM32   = 3,
    LCFCPUID_ARM64   = 4
} LCFCPUID;

/* NTSTATUS is not provided by this MinGW's windows headers; vmmdll.h uses
 * it as a plain return code type. */
#ifndef __NTSTATUS_DEFINED__
#define __NTSTATUS_DEFINED__
typedef long NTSTATUS;
#endif

/* Opaque placeholders: vmmdll.h only passes these around by pointer in
 * prototypes this project does not call, so exact layouts are irrelevant. */
typedef struct tdLC_CONFIG_ERRORINFO { long _Placeholder; }
    LC_CONFIG_ERRORINFO, *PLC_CONFIG_ERRORINFO, **PPLC_CONFIG_ERRORINFO;

/* WARNING: This stub's MEM_SCATTER layout differs from the official
 * LeechCore SDK (omits version/f/etc. header fields). NEVER pass this
 * struct to VMMDLL_MemReadScatter or any LeechCore API — this project
 * only uses VMMDLL_Scatter_PrepareEx / VMMDLL_Scatter_ExecuteRead. */
typedef struct tdMEM_SCATTER {
    unsigned long long va;
    unsigned int       cb;
    unsigned char     *pb;
    unsigned int       cbRead;
} MEM_SCATTER, *PMEM_SCATTER, *PPMEM_SCATTER;

#ifdef __cplusplus
}
#endif

#endif /* __LEECHCORE_H__ */