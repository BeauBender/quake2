/* TASK427: the stub the tests are written against; the next commit fills it */
#include "header/rm_marks.h"

int rm_mark_parse(int argc, const char *const *argv, rm_mark_hit_t *hit) { (void)argc; (void)argv; (void)hit; return 0; }
float rm_mark_radius(int kind) { (void)kind; return 0.0f; }
float rm_mark_angle(const float *origin) { (void)origin; return 0.0f; }
void rm_mark_basis(const float *normal, float angle, float *right, float *up) { (void)normal; (void)angle; (void)right; (void)up; }
int rm_mark_face_ok(const rm_mark_hit_t *hit, const float *fnormal, float fdist) { (void)hit; (void)fnormal; (void)fdist; return 0; }
int rm_mark_clip(const rm_mark_hit_t *hit, float angle, const float *poly, int stride, int n, const float *fnormal, rm_mark_t *m) { (void)hit; (void)angle; (void)poly; (void)stride; (void)n; (void)fnormal; (void)m; return 0; }
void rm_mark_uv(int kind, float s, float t, float *uv) { (void)kind; (void)s; (void)t; (void)uv; }
void rm_marks_clear(rm_marks_t *r) { (void)r; }
int rm_marks_add(rm_marks_t *r, const rm_mark_t *m) { (void)r; (void)m; return 0; }
int rm_marks_expire(rm_marks_t *r, float now) { (void)r; (void)now; return 0; }
float rm_marks_fade(const rm_marks_t *r, int i, float now) { (void)r; (void)i; (void)now; return 0.0f; }
long rm_marks_emit(const rm_marks_t *r, float now, rm_mark_vert_t *out, long cap) { (void)r; (void)now; (void)out; (void)cap; return 0; }
void rm_mark_texture(unsigned char *rgba) { (void)rgba; }
