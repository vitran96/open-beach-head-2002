/* Rotating vehicle viewer for the nine data pages (SPEC-UI-061). */
#ifndef OBH_UI_VEHICLE_H
#define OBH_UI_VEHICLE_H
#include <raylib.h>
#define UI_VEHICLES 9
const Texture2D *ui_vehicle_render(int index, float t, int w, int h);   /* NULL = no model, draw nothing */
void ui_vehicle_shutdown(void);
#endif
