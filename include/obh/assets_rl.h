/* raylib glue for obh/assets.h. Needs raylib only for the types (+ LoadWave); no window required. */
#ifndef OBH_ASSETS_RL_H
#define OBH_ASSETS_RL_H
#include <raylib.h>
#include "obh/assets.h"
/* Take ownership of the pixel buffer (img/m are emptied). Free with UnloadImage. */
Image obh_image_to_rl(ObhImage *img);
Image obh_map_to_rl(ObhMap *m);                 /* GRAYSCALE; the mmap is a class index, not a colour */
void obh_image_black_to_alpha(Image *img);      /* colour-key / luma-key helper: black -> alpha 0 */
/* Mesh of an object (Instance/Copy followed). tex = texture slot to keep, -1 untextured, -2 all.
   Per-polygon Color goes in mesh.colors. CPU-side only: call UploadMesh yourself. Empty mesh (vertexCount 0) if none. */
Mesh obh_geom_mesh(const ObhGeom *g, int slot, int tex);
Wave obh_pcm_to_wave(const ObhPcm *p);          /* sonidos entry; copies the data */
Wave obh_wave_load(const char *rel);            /* standard WAV via raylib, resolved through the asset resolver */
#endif
