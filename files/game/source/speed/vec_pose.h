/*
VEC_POSE.H

Halo 360 FPS (2026-12-28): an animation's frame turned into the nodes' orientations by the 360's vector unit (vec_pose.c), beside the loops of
source/models/model_animations.c that do it:

  vec_pose_frame   animation_get_node_orientations: a frame's rotations, sixteen bits a part, made numbers; its translations and scales copied
  vec_pose_aim     aiming_screen_apply: four frames of an aiming pose, blended by the yaw and then by the pitch, and put on the nodes' rotations

The console's processor has no way from its integer unit to its float unit but through memory, some 40 to 80 cycles each time: sixteen times a node in an
aiming pose, besides three square roots and three divisions. The vector unit turns the numbers in its registers, four nodes at once. The same
orientations to the last bit (vec_pose.c says why); what it cannot promise that for is done by the game's own functions, node by node.
*/
#ifndef __VEC_POSE_H
#define __VEC_POSE_H

struct animation;

/* Both for an animation that is not compressed. The result: how many of the nodes were left to the game's own functions; -1: nothing was done, the caller
does it all (more nodes than the engine's arrays hold) */
long vec_pose_frame(struct animation const *animation, byte const *data, byte const *default_data, struct real_orientation *node_orientations);
/* frames: at yaw and pitch, at the next yaw, at the next pitch, at both (data00, data10, data01, data11) */
long vec_pose_aim(struct animation const *animation, byte const *const frames[4], real yaw_fraction, real pitch_fraction,
	struct real_orientation *node_orientations);

#endif
