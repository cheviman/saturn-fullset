/**
 *    Name:         scene.c
 *    Description:  libgame2d's scenes (#46): the game's loop, and the part of the game it runs (a title, a level).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include "game2d-internal.h"

static const Scene *_scene;
static const Scene *_next;

void
setScene(const Scene *scene)
{
	GAME2D_READY("setScene");
	assert((scene != NULL) && (scene->update != NULL) && (scene->draw != NULL) &&
	    "setScene: a scene without its update or its draw");
	_next = scene;
}

void
runScenes(const Scene *first)
{
	setScene(first);

	while (true) {
		// enter and leave can ask for another scene: each one asked for is entered, and left, in turn.
		while (_next != NULL) {
			const Scene * const next = _next;

			_next = NULL;
			if ((_scene != NULL) && (_scene->leave != NULL)) {
				_scene->leave();
			}
			_scene = next;
			if (_scene->enter != NULL) {
				_scene->enter();
			}
		}

		_scene->update();
		_scene->draw();
		endFrame();
	}
}
