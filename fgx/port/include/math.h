/* FGX: not (yet) in the FGX toolchain's headers.  The float functions are
 * fgx/port/fgx_math.c's; prototyped, so a float argument is not promoted. */
#ifndef FGX_MATH_H
#define FGX_MATH_H
float sqrtf(float x);
float roundf(float x);
float sinf(float x);
float cosf(float x);
float fabsf(float x);
float floorf(float x);
float powf(float x, float y);
#define M_PI 3.14159265358979323846
#endif
