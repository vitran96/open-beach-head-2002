/* Pure fit math for SPEC-ENGINE-060/062 (no raylib): scale a logical size into an output, centred. */
#ifndef OBH_VIEW_FIT_H
#define OBH_VIEW_FIT_H
typedef struct { float s; int x, y, w, h; } ViewFit;
ViewFit view_fit(int out_w, int out_h, int log_w, int log_h);
void view_unfit(const ViewFit *f, float px, float py, float *lx, float *ly);   /* output pixel -> logical coordinate */
float view_hfov_deg(float aspect);                                              /* fixed vertical FOV 2*atan(0.375): Hor+ */
#endif
