/**
 *    Name:         animation.c
 *    Description:  libgame2d's animations (#46): which of a sheet's frames shows, counted in the game's frames.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (steps: frames of different lengths, #691)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "game2d-internal.h"

static void
_check(const Animation *animation)
{
	assert((animation != NULL) && (animation->count > 0) && ((animation->steps != NULL) || (animation->ticks > 0)) &&
	    "game2d: an animation with no frames, or frames of no ticks");
	(void)animation;
}

// The game's frames it takes from its start to its end.
static unsigned int
_length(const Animation *animation)
{
	if (animation->steps != NULL) {
		return animation->steps[animation->count - 1U].end;
	}
	return (unsigned int)animation->count * animation->ticks;
}

void
updateAnimation(Animation *animation)
{
	_check(animation);

	const unsigned int length = _length(animation);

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

	if (animation->steps != NULL) {
		// The first step that ends after now; past its end, the last.
		unsigned int low = 0;
		unsigned int high = animation->count - 1U;

		while (low < high) {
			const unsigned int middle = (low + high) / 2;

			if (animation->elapsed < animation->steps[middle].end) {
				high = middle;
			} else {
				low = middle + 1U;
			}
		}
		return animation->first + animation->steps[low].frame;
	}

	const unsigned int at = animation->elapsed / animation->ticks;

	// Past its end, one that doesn't loop stays on its last frame.
	return animation->first + (int)((at < animation->count) ? at : (animation->count - 1U));
}

bool
isAnimationOver(const Animation *animation)
{
	_check(animation);
	return !animation->loop && (animation->elapsed >= _length(animation));
}

void
drawAnimation(Sprite sprite, const Animation *animation, int x, int y, Flip flip)
{
	drawSpriteFrame(sprite, getAnimationFrame(animation), x, y, flip);
}
