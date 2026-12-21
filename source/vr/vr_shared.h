/*
 * Warfork VR - types partagés entre le client (OpenXR), le cgame (caméra, visée, arme) et ref_gl (rendu).
 *
 * Repère : celui du moteur (x avant, y GAUCHE, z haut), en unités de jeu, dans l'espace de jeu OpenXR
 * LOCAL (le lacet du corps N'EST PAS appliqué : le cgame l'ajoute).
 * Axes 3x3 : axis[0..2]=avant, axis[3..5]=gauche, axis[6..8]=haut (même convention que mat3_t / AnglesToAxis).
 * Angles moteur [PITCH, YAW, ROLL] en degrés (yaw positif = gauche, pitch positif = vers le bas).
 */
#ifndef WF_VR_SHARED_H
#define WF_VR_SHARED_H

typedef struct {
	float origin[3];
	float axis[9];
	float angles[3];
} vr_pose_t;

typedef struct {
	vr_pose_t pose;        /* pose de l'oeil dans l'espace de jeu */
	float tan[4];          /* tan(angleLeft), tan(angleRight), tan(angleUp), tan(angleDown) ; gauche et bas négatifs */
} vr_eye_t;

typedef struct {
	int active;            /* 1 quand la session OpenXR tourne : le jeu doit rendre en VR */
	vr_pose_t head;
	vr_eye_t eye[2];
	int aimValid, gripValid;
	vr_pose_t aim;         /* manette droite, pose "aim" (le rayon pointe selon axis avant) */
	vr_pose_t grip;        /* manette droite, pose "grip" (la main) */
	float turnYaw;         /* cap du corps = cl.viewangles[YAW] (stick droit), sans delta_angles */
	float worldScale;      /* unités de jeu par mètre */
	int leftValid;
	vr_pose_t left;        /* manette gauche, pose "aim" (déplacement orienté main, vr_movedir 1) */
} vr_state_t;

/* Cibles de rendu d'une image, données par le client à ref_gl avant R_BeginFrame. */
typedef struct {
	int width, height;             /* taille de rendu d'un oeil */
	unsigned int eyeColorTex[2];   /* textures GL des images de swapchain acquises */
	unsigned int hudColorTex;      /* texture GL de la couche 2D (HUD, menus, console) */
	int hudWidth, hudHeight;       /* égal à la taille vidéo du moteur (viddef) */
	int msaaSamples;               /* 1 = sans, 4 = MSAA sur tuile (GL_EXT_multisampled_render_to_texture) */
} vr_targets_t;

#endif
