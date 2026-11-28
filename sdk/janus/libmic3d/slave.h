/**
 *    Name:         slave.h
 *    Description:  libmic3d's hand-off to the slave SH-2 (#115): the slave's job, posting it and waiting for it,
 *                  and the end of a frame for the slave's time.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _MIC3D_SLAVE_H_
#define _MIC3D_SLAVE_H_

#include "points.h"

// The slave's job, for the master to fill (__points_job_fill) before __slave_job_post.
points_job_t *__slave_job_get(void);
// Hands the job to the slave, which works it out while the master does its own part.
void __slave_job_post(void);
// Waits for the slave to end the job posted last.
void __slave_job_wait(void);
// The frame's end (render_end): the slave's time since the last one becomes what render_slave_perf_get gives.
void __slave_frame_end(void);

#endif /* !_MIC3D_SLAVE_H_ */
