#ifndef OBH_GFX_PRIV_H
#define OBH_GFX_PRIV_H
#include <raylib.h>
enum { TM_OPAQUE, TM_ADD, TM_KEYED, TM_MULT, TM_INV };   /* ADD = screen blend, INV = dst*(1-src) */
/* Texture of a Geometry.3D TextureMap/ColorKeyed slot (loaded on first use); id 0 if missing. */
Texture2D gfx_tex(int slot, int *mode);
#endif
