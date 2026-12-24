/* The square all particles of one material are drawn with (particles.c); body_emit.c has materials of its own. */
#ifndef OSK_FX_PARTICLES_QUAD_H
#define OSK_FX_PARTICLES_QUAD_H

#include <osk/mesh.h>

#include "asset/resource.h"

OskResMesh osk_particles_quad(const OskMaterial *m, u64 key); /* 0 = no memory */

#endif
