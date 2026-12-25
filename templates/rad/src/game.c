/*
 * game.c - rad template: a maze game made of scenes, with no game logic in
 * C. Pick up every gem, keep away from the guards; level 2 adds a hunter
 * and a time limit.
 *
 * Everything lives in assets/: the maze (made with
 * `a26 playfield new maze --from maze`), the sprites, the sounds and two
 * scenes (level1.json, level2.json). Open them in VCS Studio to move the
 * actors around or change their behavior, then press Run.
 *
 * on_scene_event() is where your own rules go; this one gives an extra
 * life every 200 points.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "assets.h"

void on_init(void)
{
    scene_start(SCENE_LEVEL1);
}

void on_vblank(void)
{
    scene_run();
}

int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    static uint32_t next_life = 200;
    (void)a; (void)b;
    if (event == EV_START && scene_score() == 0) next_life = 200;
    if (event == EV_PICKUP && scene_score() + 20 >= next_life) {
        scene_set_lives(scene_lives() + 1);
        next_life += 200;
    }
    return 0;                       /* 0: the engine does the rest */
}
