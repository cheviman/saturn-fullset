/**
 *    Name:         animation.c
 *    Description:  libgame2d's animations (#46): which of a sheet's frames shows, counted in the game's frames.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "game2d-internal.h"

static void
_check(const Animation *animation)
{
	assert((animation != NULL) && (animation->count > 0) && (animation->ticks > 0) &&
	    "game2d: an animation with no frames, or frames of no ticks");
	(void)animation;
}

void
updateAnimation(Animation *animation)
{
	_check(animation);

	const unsigned int length = (unsigned int)animation->count * animation->ticks;

	if (animation->elapsed < length) {
		animation->elapsed++;
	}
	if (animation->loop && (animation->elapsed >= length)) {
		animation->elapsed = 0;
	}
}

void
resetAnimation(Animation *animation)
{
	_check(animation);
	animation->elapsed = 0;
}

int
getAnimationFrame(const Animation *animation)
{
	_check(animation);

	const unsigned int at = animation->elapsed / animation->ticks;

	// Past its end, one that doesn't loop stays on its last frame.
	return animation->first + (int)((at < animation->count) ? at : (animation->count - 1U));
}

bool
isAnimationOver(const Animation *animation)
{
	_check(animation);
	return !animation->loop && (animation->elapsed >= (unsigned int)animation->count * animation->ticks);
}

void
drawAnimation(Sprite sprite, const Animation *animation, int x, int y, Flip flip)
{
	drawSpriteFrame(sprite, getAnimationFrame(animation), x, y, flip);
}
