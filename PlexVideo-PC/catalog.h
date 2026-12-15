/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "ui.h"
#include "resume_store.h"

/* All entry points run on the player thread. Workers own snapshots of their
 * requests and never access the live UI or resume store. */
void catalog_load(struct ui *u, const struct pv_config *cfg, const struct pv_resume_store *store);
int catalog_poll(struct ui *u);
void catalog_cancel(void);
void catalog_next(struct ui *u, const struct pv_config *cfg);
const struct pv_episode_position *catalog_next_position(void);
/* The only blocking entry point. Call at shutdown, not when hiding the phone. */
int catalog_finish(void);
