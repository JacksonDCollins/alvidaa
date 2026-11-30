/* ARM32 compile-only data: no entry point, calls, or graphics initialization. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
/* Vendor direct/conf.h uses pthread types without including their header. */
#include <pthread.h>
#include <directfb.h>

static_assert(sizeof(void *) == 4, "measure the ARM32 ABI, not the host ABI");
static_assert(sizeof(size_t) == 4, "unexpected size_t ABI");

struct layout_record {
    char name[60];
    uint32_t value;
};
static_assert(sizeof(struct layout_record) == 64, "report record format");

#define SIZE(type) {#type ".sizeof", sizeof(type)}
#define OFFSET(type, field) {#type "." #field, offsetof(type, field)}

__attribute__((section(".alvidaa_abi"), used))
const struct layout_record alvidaa_abi[] = {
    {"format", 1},
    {"pointer.size", sizeof(void *)},
    SIZE(Lock4Parameter),
    OFFSET(Lock4Parameter, size),
    OFFSET(Lock4Parameter, ret_ptr),
    OFFSET(Lock4Parameter, ret_phys),
    OFFSET(Lock4Parameter, ret_pitch),
    OFFSET(Lock4Parameter, ret_fd),
    OFFSET(Lock4Parameter, ret_type),
    OFFSET(Lock4Parameter, ret_offset),
    SIZE(DFBWindowDescription),
    OFFSET(DFBWindowDescription, flags),
    OFFSET(DFBWindowDescription, width),
    OFFSET(DFBWindowDescription, height),
    OFFSET(DFBWindowDescription, posx),
    OFFSET(DFBWindowDescription, posy),
    OFFSET(DFBWindowDescription, options),
    {"DWDESC_OPTIONS", DWDESC_OPTIONS},
    {"DWOP_GHOST", DWOP_GHOST},
    SIZE(DFBSurfaceDescription),
    SIZE(DFBDisplayLayerConfig),
    SIZE(IDirectFB),
    OFFSET(IDirectFB, AddRef),
    OFFSET(IDirectFB, Release),
    OFFSET(IDirectFB, GetDisplayLayer),
    SIZE(IDirectFBDisplayLayer),
    OFFSET(IDirectFBDisplayLayer, Release),
    OFFSET(IDirectFBDisplayLayer, CreateWindow),
    SIZE(IDirectFBWindow),
    OFFSET(IDirectFBWindow, Release),
    OFFSET(IDirectFBWindow, GetSurface),
    OFFSET(IDirectFBWindow, SetOpacity),
    OFFSET(IDirectFBWindow, GetOpacity),
    OFFSET(IDirectFBWindow, Destroy),
    SIZE(IDirectFBSurface),
    OFFSET(IDirectFBSurface, Release),
    OFFSET(IDirectFBSurface, GetSize),
    OFFSET(IDirectFBSurface, GetPixelFormat),
    OFFSET(IDirectFBSurface, Clear),
    OFFSET(IDirectFBSurface, Flip),
    OFFSET(IDirectFBSurface, Lock),
    OFFSET(IDirectFBSurface, Lock3),
    OFFSET(IDirectFBSurface, Lock4),
    OFFSET(IDirectFBSurface, Unlock),
};
