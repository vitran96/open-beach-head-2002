/* Original ray-vs-shape hit test (SPEC-GAME-107, BH2.exe 0x423D9D..0x424896) and the entity pose it is given (SPEC-GAME-109). */
#include "game_int.h"

/* M = Ry * Rx * Rz (0x403EC6 reset, 0x40464D, 0x404511, 0x4045AF), each step in float, row-major; a zero angle skips its step like the original. */
void ent_matrix(float yaw, float pitch, float roll, float E[9]) {
    for (int i = 0; i < 9; i++) E[i] = i % 4 == 0;
    for (int s = 0; s < 3; s++) {
        float ang = s == 0 ? roll : s == 1 ? pitch : yaw;
        if (ang == 0) continue;
        double r = D2R(ang);
        float sn = (float)sin(r), cs = (float)cos(r);
        for (int c = 0; c < 3; c++) {
            float a = E[c], b = E[3 + c], d = E[6 + c];
            if (s == 0) { E[c] = a * cs - b * sn; E[3 + c] = b * cs + a * sn; }        /* Rz */
            else if (s == 1) { E[3 + c] = b * cs - d * sn; E[6 + c] = d * cs + b * sn; } /* Rx */
            else { E[c] = a * cs + d * sn; E[6 + c] = d * cs - a * sn; }                /* Ry */
        }
    }
}

int ray_shape_hit(const ObhShapeData *sd, int si, const float E[9], const float rp[3], const GameRay *ray) {
    const double L = ray->len, dx = ray->d[0], dy = ray->d[1], dz = ray->d[2];
    /* ray frame: the ray is the -Z axis (2.1); NaN in, no hit out, like the original */
    float Y = (float)acos(-dz / sqrt(dx * dx + dz * dz));
    if (dx < 0.0) Y = -Y;
    double P = asin(-dy);
    float cP = (float)cos(P), sP = (float)sin((float)P), cY = (float)cos((double)Y), sY = (float)sin((double)Y);
    const float R[9] = { cY, 0, sY, sP * sY, cP, -cY * sP, -cP * sY, sP, cP * cY };
    float T[3], t[3], F[3][3];
    for (int i = 0; i < 3; i++) T[i] = (float)((double)rp[i] - ray->o[i]);
    for (int i = 0; i < 3; i++) {
        const float *Ri = &R[3 * i];
        t[i] = (float)((double)Ri[0] * T[0] + (double)Ri[1] * T[1] + (double)Ri[2] * T[2]);
        for (int j = 0; j < 3; j++) F[i][j] = (float)((double)Ri[0] * E[j] + (double)Ri[1] * E[3 + j] + (double)Ri[2] * E[6 + j]);
    }
    const ObhShape *s = &sd->shapes[si];
    float best = -32768.0f; int result = -1;
    for (int p = s->first_poly; p < s->first_poly + s->n_poly; p++) {
        const ObhShapePoly *pl = &sd->polys[p];
        enum { MAXV = 65 };                                   /* the parser caps a polygon at 64 vertices (+1 closing); the real data peaks at 16 */
        if (pl->n < 3 || pl->n > MAXV - 1) continue;
        float v[MAXV][3], mn[3] = { 9999.0f, 9999.0f, 9999.0f }, mx[3] = { -9999.0f, -9999.0f, -9999.0f };
        for (int i = 0; i < pl->n; i++) {
            const float *m = &sd->verts[3 * (pl->first + i)];
            for (int a = 0; a < 3; a++) {
                v[i][a] = (float)((double)m[0] * F[a][0] + (double)m[1] * F[a][1] + (double)m[2] * F[a][2] + t[a]);
                if (v[i][a] < mn[a]) mn[a] = v[i][a];
                if (v[i][a] > mx[a]) mx[a] = v[i][a];
            }
        }
        if (mn[0] > 0 || mx[0] < 0 || mn[1] > 0 || mx[1] < 0 || mn[2] >= 0 || mx[2] <= -L) continue;   /* 2.3 step 2 */
        memcpy(v[pl->n], v[0], sizeof v[0]);
        int nR = 0, nL = 0; float xR = 0, zR = 0, xL = 0, zL = 0;
        for (int i = 0; i < pl->n; i++) {
            float a[3], b[3];
            memcpy(a, v[i], sizeof a); memcpy(b, v[i + 1], sizeof b);
            if (a[1] > b[1]) { float w[3]; memcpy(w, a, sizeof w); memcpy(a, b, sizeof a); memcpy(b, w, sizeof b); }
            if (!(a[1] <= 0 && 0 <= b[1]) || a[1] == b[1]) continue;
            float sx = (float)(((double)b[0] - a[0]) / ((double)b[1] - a[1])), sz = (float)(((double)b[2] - a[2]) / ((double)b[1] - a[1]));
            float xc = (float)(-(double)a[1] * sx + a[0]), zc = (float)(-(double)a[1] * sz + a[2]);
            if (xc > 0) { xR = xc; zR = zc; nR++; } else if (xc < 0) { xL = xc; zL = zc; nL++; }   /* last crossing per side */
        }
        if (nR < 1 || nL < 1) continue;
        float m = xL == xR ? 0.0f : (float)(((double)zL - zR) / ((double)xL - xR));
        float zhit = (float)(-(double)xR * m + zR);
        if (zhit > -L && zhit > best && zhit < 0) { best = zhit; result = pl->part; }   /* nearest polygon wins, ties keep the first */
    }
    return result;
}
