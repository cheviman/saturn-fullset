# Fixed-point math

The SH-2 has no floating point. A `float` is worked out in software, so a game keeps its numbers in `fix16_t`: 32
bits, 16 for the whole part and 16 for the fraction. It goes from -32768 to 32767.99998, in steps of 1/65536.

## Numbers

```c
#include <gamemath/fix16.h>

fix16_t
fall(fix16_t height, fix16_t *speed)
{
	const fix16_t gravity = FIX16(0.25); // worked out by the compiler

	*speed = *speed + gravity;
	height = height - fix16_mul(*speed, FIX16(0.5));
	return height;
}

int32_t
to_dots(fix16_t height)
{
	return fix16_int32_to(height); // and fix16_int32_from makes a fix16_t of a whole number
}
```

`+` and `-` work as they are. `*` and `/` don't: use `fix16_mul` and `fix16_div`. Nothing checks for overflow, so 200
times 200 wraps around.

## Angles

An `angle_t` has 65,536 steps in a turn, so a sum wraps as an angle does.

```c
#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_trig.h>

void
step(fix16_t *x, fix16_t *y, angle_t heading, fix16_t speed)
{
	fix16_t sin;
	fix16_t cos;

	fix16_sincos(heading, &sin, &cos);
	*x += fix16_mul(cos, speed);
	*y += fix16_mul(sin, speed);
}

angle_t
aim(fix16_t dx, fix16_t dy)
{
	return fix16_atan2(dy, dx); // within 0.0044 degrees
}
```

`DEG2ANGLE(90.0)` and `RAD2ANGLE` make constants.

`fix16_sin`, `fix16_cos` and `fix16_sincos` read a table of 1024 steps a turn, so their value holds for 64 angles and
then jumps. A turn slower than that takes `fix16_sincos_fine`, which turns the nearest entry of the same table by what is
left of the angle: within 2 steps of 1/65536 of the true value, in about twice the cycles of `fix16_sincos`.
`fix16_sincos_trunc`, from a table of its own of 32 KB, gives the true value cut toward zero at every angle:

```c
#include <gamemath/angle.h>
#include <gamemath/fix16/fix16_mat43.h>
#include <gamemath/fix16/fix16_trig.h>

void
turn_slowly(const fix16_mat43_t *model, angle_t heading, fix16_mat43_t *turned)
{
	fix16_t sine;
	fix16_t cosine;

	fix16_sincos_fine(heading, &sine, &cosine);
	fix16_mat43_y_sincos_rotate(model, sine, cosine, turned);
}
```

## Vectors

```c
#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_vec3.h>

bool
sees(const fix16_vec3_t *from, const fix16_vec3_t *forward, const fix16_vec3_t *target)
{
	fix16_vec3_t way = {
		.x = target->x - from->x,
		.y = target->y - from->y,
		.z = target->z - from->z
	};

	if (fix16_vec3_length(&way) > FIX16(100.0)) {
		return false; // too far
	}
	fix16_vec3_normalize(&way);
	return fix16_vec3_dot(&way, forward) > FIX16(0.7); // inside about 45 degrees
}
```

`fix16_vec3_sqr_length` is right only for a length under 181: past it the square doesn't fit.

## A matrix that turns and moves

`fix16_mat43_t` is a rotation and a translation, what libmic3d takes for a model.

```c
#include <gamemath/angle.h>
#include <gamemath/fix16.h>
#include <gamemath/fix16/fix16_vec3.h>
#include <gamemath/fix16/fix16_mat43.h>

void
turret_tip(angle_t turn, fix16_vec3_t *tip)
{
	const fix16_vec3_t barrel = FIX16_VEC3_INITIALIZER(0.0, 0.0, 12.0);
	fix16_mat43_t m;

	fix16_mat43_identity(&m);
	fix16_mat33_y_rotate(&m.rotation, turn, &m.rotation);
	m.translation = FIX16_VEC3(100.0, 0.0, 40.0);

	fix16_mat43_pos3_mul(&m, &barrel, tip); // turned, then moved
}
```

## Limits and costs

- A division takes the division unit 39 cycles. The CPU can do something else meanwhile: `cpu_divu_*` starts one and
  reads it later.
- The unit has one set of registers. `fix16_div`, `fix16_atan2` and `fix16_vec3_normalize` use it, so don't call them
  from an interrupt handler.
- A unit vector takes about 230 cycles, and 206 with `fix16_vec3_normalize_table_newton2`, which doesn't divide. Both
  measured in the emulator.
