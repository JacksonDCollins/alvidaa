/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "launcher.h"
/* Small built-in uppercase prototype font; no font service or external assets. */
static const unsigned char letters[26][7] = {
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
 {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};
static DFBResult text(IDirectFBSurface *s, const char *label, int x, int y, int scale)
{
    DFBRectangle pixels[256]; unsigned count = 0;
    for (; *label; ++label, x += 6 * scale) {
        if (*label < 'A' || *label > 'Z') continue;
        for (unsigned row=0; row<7; ++row) for (unsigned col=0; col<5; ++col) {
            if (!(letters[*label-'A'][row] & (16u >> col))) continue;
            pixels[count++] = (DFBRectangle){x+(int)col*scale,y+(int)row*scale,scale,scale};
            if (count == 256) { DFBResult r=s->FillRectangles(s,pixels,(int)count); if(r!=DFB_OK)return r;count=0; }
        }
    }
    return count ? s->FillRectangles(s,pixels,(int)count) : DFB_OK;
}
#define CHECK(call) do { DFBResult r=(call); if(r!=DFB_OK)return r; } while(0)
DFBResult launcher_draw(IDirectFBSurface *s, int width, int height, const struct launcher_model *m)
{
    static const char *labels[] = {"PLEX","NETFLIX","PRIME VIDEO","YOUTUBE","LOCAL MEDIA","RETURN TO TV"};
    if (!s || !m || m->selected>=6 || width<640 || height<360) return DFB_INVARG;
    int scale=width/640, margin=width/20, gap=width/60;
    int tile_w=(width-2*margin-2*gap)/3, tile_h=height/5, top=height/3;
    CHECK(s->SetDrawingFlags(s,DSDRAW_NOFX));
    CHECK(s->Clear(s,12,17,26,255));
    CHECK(s->SetColor(s,236,241,248,255));
    CHECK(text(s,"ALVIDAA",margin,height/12,scale*2));
    CHECK(text(s,"DIRECTFB PROTOTYPE",margin,height/5,scale));
    for(unsigned i=0;i<6;++i) {
        int x=margin+(int)(i%3)*(tile_w+gap), y=top+(int)(i/3)*(tile_h+gap);
        CHECK(s->SetColor(s,i==m->selected?66:31,i==m->selected?168:42,i==m->selected?224:59,255));
        CHECK(s->FillRectangle(s,x,y,tile_w,tile_h));
        CHECK(s->SetColor(s,255,255,255,255));
        CHECK(text(s,labels[i],x+scale*4,y+tile_h/2-3*scale,scale));
    }
    CHECK(s->SetColor(s,190,203,218,255));
    CHECK(text(s,m->notice?"APP LAUNCH NOT CONNECTED":"ARROWS MOVE   OK SELECT   BACK RETURN TO TV",margin,height*9/10,scale));
    return s->Flip(s,NULL,DSFLIP_WAITFORSYNC);
}
