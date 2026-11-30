/* Test double only: intentionally NOT a vendor ABI layout or deployable header. */
#ifndef ALVIDAA_TEST_DIRECTFB_H
#define ALVIDAA_TEST_DIRECTFB_H

typedef int DFBResult;
typedef int DFBDisplayLayerID;
enum { DFB_OK = 0, DFB_FAILURE = -1, DFB_INVARG = -2, DLID_PRIMARY = 0 };
enum { DWDESC_WIDTH = 1, DWDESC_HEIGHT = 2, DWDESC_POSX = 4,
       DWDESC_POSY = 8, DWDESC_OPTIONS = 16, DWOP_GHOST = 32, DWDESC_PIXELFORMAT = 64 };
typedef int DFBSurfacePixelFormat;
typedef int DFBSurfaceLockFlags;
enum { DSPF_UNKNOWN = 0, DSPF_ARGB = 1, DSLF_WRITE = 2 };
typedef struct {
    unsigned flags;
    int width, height, posx, posy;
    unsigned options;
    DFBSurfacePixelFormat pixelformat;
} DFBWindowDescription;

enum { DSFLIP_NONE = 0 };
typedef struct { int unused; } DFBRegion;
typedef int DFBSurfaceFlipFlags;
typedef struct IDirectFBSurface IDirectFBSurface;
struct IDirectFBSurface {
    DFBResult (*GetSize)(IDirectFBSurface *, int *, int *);
    DFBResult (*GetPixelFormat)(IDirectFBSurface *, DFBSurfacePixelFormat *);
    DFBResult (*Lock)(IDirectFBSurface *, DFBSurfaceLockFlags, void **, int *);
    DFBResult (*Unlock)(IDirectFBSurface *);
    DFBResult (*Clear)(IDirectFBSurface *, unsigned char, unsigned char, unsigned char, unsigned char);
    DFBResult (*Flip)(IDirectFBSurface *, const DFBRegion *, DFBSurfaceFlipFlags);
    DFBResult (*Release)(IDirectFBSurface *);
};
typedef struct IDirectFBWindow IDirectFBWindow;
typedef struct IDirectFBDisplayLayer IDirectFBDisplayLayer;
typedef struct IDirectFB IDirectFB;
struct IDirectFBWindow {
    DFBResult (*GetOpacity)(IDirectFBWindow *, unsigned char *);
    DFBResult (*SetOpacity)(IDirectFBWindow *, unsigned char);
    DFBResult (*Destroy)(IDirectFBWindow *);
    DFBResult (*Release)(IDirectFBWindow *);
    DFBResult (*GetSurface)(IDirectFBWindow *, IDirectFBSurface **);
};
struct IDirectFBDisplayLayer {
    DFBResult (*CreateWindow)(IDirectFBDisplayLayer *, const DFBWindowDescription *, IDirectFBWindow **);
    DFBResult (*Release)(IDirectFBDisplayLayer *);
};
struct IDirectFB {
    DFBResult (*AddRef)(IDirectFB *);
    DFBResult (*GetDisplayLayer)(IDirectFB *, DFBDisplayLayerID, IDirectFBDisplayLayer **);
    DFBResult (*Release)(IDirectFB *);
};
#endif
