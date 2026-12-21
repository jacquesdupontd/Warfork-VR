/*
Warfork VR - caméra 6DoF, visée à la manette droite, arme dans la main, viseur 3D.

Repères : l'état OpenXR (vr_state_t) est dans l'espace de jeu local, sans le lacet du corps.
Monde = lacet du corps (cap du stick + delta_angles) appliqué à la pose suivie.
La tête ne sert qu'au rendu et au déplacement. Angles envoyés au serveur : le cap du déplacement hors tir,
la visée pendant le tir.
*/

#include "cg_local.h"

#ifdef WF_VR

#include "../vr/vr_shared.h"

#define VR_AIM_RANGE		8192.0f
#define VR_MAX_LEAN			40.0f	// décalage horizontal maxi de la tête par rapport au corps (unités)
#define VR_MAX_DOWN			36.0f
#define VR_MAX_UP			20.0f
#define VR_PROJ_FADE		600.0f	// distance sur laquelle un projectile rejoint sa vraie trajectoire
#define VR_JOIN_DELAY		2000
#define VR_JOIN_TRIES		5
#define VR_ATTACK_HOLD		150		// ms : la visée reste envoyée après le relâchement (faisceau qui finit)

extern cvar_t *cg_crosshair_color;

static cvar_t *vr_autojoin;
static cvar_t *vr_crosshair;	// diamètre apparent du viseur en degrés, 0 = coupé
static cvar_t *vr_gunscale;
static cvar_t *vr_gunx, *vr_guny, *vr_gunz;	// décalage de l'arme : avant, droite, haut (unités)
static cvar_t *vr_movesnap;		// recale le déplacement sur les axes du pmove (degrés)
static cvar_t *vr_aircone;		// en l'air, stick à moins de ce nombre de degrés d'un axe = cet axe (45 = toujours)
static cvar_t *vr_trace;		// 1 = journal des déplacements dans le journal console (logconsole)
static cvar_t *vr_movedir;		// déplacement orienté : 0 = tête, 1 = main gauche
static cvar_t *vr_debug;		// tests : 1 = position, cap et commande deux fois par seconde ; 2 = une ligne par image

static struct
{
	vr_state_t state;

	float turnYaw;			// cap écrit par CG_VR_ModifyCmd (plus frais que state.turnYaw)
	int turnFrame;
	short viewDelta;		// delta_angles[YAW] utilisé par la vue
	short alignDelta;		// dernier delta_angles[YAW] vu par la commande
	bool aligned;

	vec3_t aimAngles;		// visée de la main droite (viseur ; envoyée au serveur pendant le tir)
	unsigned int attackTime;	// dernière commande avec l'attaque
	vec3_t headPos;			// tête dans le monde
	float bodyYaw;
	mat3_t headAxis;		// avant, gauche, haut

	bool joinDone;
	int joinTries;
	unsigned int joinTime;
} vrs;

static void CG_VR_RotateYaw( const float *in, float yaw, vec3_t out )
{
	float a = DEG2RAD( yaw ), c = cos( a ), s = sin( a );
	float x = in[0], y = in[1];

	out[0] = x * c - y * s;
	out[1] = x * s + y * c;
	out[2] = in[2];
}

static void CG_VR_AxisYaw( const float *in, float yaw, mat3_t out )
{
	for( int i = 0; i < 3; i++ )
		CG_VR_RotateYaw( &in[i*3], yaw, &out[i*3] );
}

// cap horizontal de la tête, stable même quand on regarde à la verticale
static float CG_VR_HeadYaw( const vr_pose_t *head )
{
	const float *f = &head->axis[0], *u = &head->axis[6];
	return RAD2DEG( atan2( f[1] - u[1] * f[2], f[0] - u[0] * f[2] ) );
}

// position de la tête : oeil du personnage + décalage suivi, sans traverser les murs
static void CG_VR_HeadPosition( const vec3_t eye, float yaw, int ignore, vec3_t out )
{
	vec3_t mins = { -4, -4, -4 }, maxs = { 4, 4, 4 };
	vec3_t start, end, offset;
	trace_t trace;

	CG_VR_RotateYaw( vrs.state.head.origin, yaw, offset );
	float len = sqrt( offset[0] * offset[0] + offset[1] * offset[1] );
	if( len > VR_MAX_LEAN )
	{
		offset[0] *= VR_MAX_LEAN / len;
		offset[1] *= VR_MAX_LEAN / len;
	}
	clamp( offset[2], -VR_MAX_DOWN, VR_MAX_UP );

	VectorCopy( eye, start );
	VectorAdd( eye, offset, end );
	CG_Trace( &trace, start, mins, maxs, end, ignore, MASK_SOLID );
	if( trace.startsolid || trace.allsolid )
		VectorCopy( eye, out );
	else
		VectorCopy( trace.endpos, out );
}

// pose d'une manette dans le monde ; sans suivi, on la place devant la tête
static void CG_VR_HandPose( const vr_pose_t *pose, bool valid, const vec3_t headPos, float yaw, vec3_t origin, mat3_t axis )
{
	if( valid )
	{
		vec3_t rel, offset;

		VectorSubtract( pose->origin, vrs.state.head.origin, rel );
		CG_VR_RotateYaw( rel, yaw, offset );
		VectorAdd( headPos, offset, origin );
		CG_VR_AxisYaw( pose->axis, yaw, axis );
		return;
	}

	CG_VR_AxisYaw( vrs.state.head.axis, yaw, axis );
	VectorMA( headPos, 10, &axis[0], origin );
	VectorMA( origin, -5, &axis[3], origin );
	VectorMA( origin, -8, &axis[6], origin );
}

static bool CG_VR_OwnPlayer( void )
{
	return !cgs.demoPlaying && cg.predictedPlayerState.POVnum == cgs.playerNum + 1 &&
		cg.frame.playerState.POVnum == cgs.playerNum + 1;
}

static void CG_VR_PlayerEye( vec3_t eye )
{
	VectorCopy( cg.predictedPlayerState.pmove.origin, eye );
	eye[2] += cg.predictedPlayerState.viewheight;
}

bool CG_VR_Active( void )
{
	return vrs.state.active != 0;
}

void CG_VR_Init( void )
{
	memset( &vrs, 0, sizeof( vrs ) );

	vr_autojoin = trap_Cvar_Get( "vr_autojoin", "1", CVAR_ARCHIVE );
	vr_crosshair = trap_Cvar_Get( "vr_crosshair", "0.4", CVAR_ARCHIVE );
	vr_gunscale = trap_Cvar_Get( "vr_gunscale", "0.5", CVAR_ARCHIVE );
	vr_gunx = trap_Cvar_Get( "vr_gunx", "0", CVAR_ARCHIVE );
	vr_guny = trap_Cvar_Get( "vr_guny", "0", CVAR_ARCHIVE );
	vr_gunz = trap_Cvar_Get( "vr_gunz", "0.5", CVAR_ARCHIVE );
	vr_movesnap = trap_Cvar_Get( "vr_movesnap", "12", CVAR_ARCHIVE );
	vr_aircone = trap_Cvar_Get( "vr_aircone", "45", CVAR_ARCHIVE );
	vr_trace = trap_Cvar_Get( "vr_trace", "0", 0 );
	vr_movedir = trap_Cvar_Get( "vr_movedir", "0", CVAR_ARCHIVE );
	vr_debug = trap_Cvar_Get( "vr_debug", "0", 0 );

	// pas d'effet de zoom ni de vue réduite dans le casque
	trap_Cvar_Set( "cg_showZoomEffect", "0" );
	trap_Cvar_Set( "cg_viewSize", "100" );

	trap_VR_GetState( &vrs.state );
}

void CG_VR_Frame( void )
{
	trap_VR_GetState( &vrs.state );
}

// le coup automatique du couteau part selon les angles envoyés : un joueur au bout de la lame veut la visée
static bool CG_VR_BladeOnTarget( const player_state_t *ps, vec3_t eye, const vec3_t aim )
{
	vec3_t dir, end;
	trace_t trace;

	if( ps->stats[STAT_WEAPON] != WEAP_GUNBLADE )
		return false;
	AngleVectors( aim, dir, NULL, NULL );
	VectorMA( eye, GS_GetWeaponDef( WEAP_GUNBLADE )->firedef_weak.timeout, dir, end );
	CG_Trace( &trace, eye, vec3_origin, vec3_origin, end, ps->POVnum, CONTENTS_BODY );
	return trace.ent > 0 && trace.ent <= gs.maxclients;
}

/*
* CG_VR_ModifyCmd
*
* cmd : visée = manette droite, corrigée de la parallaxe (envoyée pendant le tir) ; déplacement relatif à la
* tête ou à la main gauche.
* viewangles : cl.viewangles, c'est-à-dire le cap du corps.
*/
void CG_VR_ModifyCmd( usercmd_t *cmd, vec3_t viewangles )
{
	vec3_t eye, headPos, hand, end, v, dir, aim;
	mat3_t handAxis;
	trace_t trace;

	trap_VR_GetState( &vrs.state );
	if( !vrs.state.active || !cgs.precacheDone || !cg.frame.valid )
		return;

	if( !CG_VR_OwnPlayer() )
	{
		vrs.aligned = false;
		return;
	}

	const player_state_t *ps = &cg.predictedPlayerState;
	const short *delta = ps->pmove.delta_angles;
	const int pmtype = ps->pmove.pm_type;
	const bool alive = pmtype == PM_SPECTATOR || ( pmtype == PM_NORMAL && ps->stats[STAT_HEALTH] > 0 );
	const float headYaw = CG_VR_HeadYaw( &vrs.state.head );

	if( alive && ( !vrs.aligned || delta[YAW] != vrs.alignDelta ) )
	{
		// apparition ou téléporteur : la TETE regarde dans le cap donné par le serveur
		viewangles[YAW] = anglemod( cg.frame.playerState.viewangles[YAW] - SHORT2ANGLE( delta[YAW] ) - headYaw );
		vrs.alignDelta = delta[YAW];
		vrs.aligned = true;
	}
	else if( vrs.aligned && delta[YAW] != vrs.alignDelta )
	{
		// mort ou gelé : la vue ne doit pas tourner toute seule
		viewangles[YAW] = anglemod( viewangles[YAW] - SHORT2ANGLE( (short)( delta[YAW] - vrs.alignDelta ) ) );
		vrs.alignDelta = delta[YAW];
	}

	vrs.turnYaw = viewangles[YAW];
	vrs.turnFrame = cg.frameCount;

	const float bodyYaw = viewangles[YAW] + SHORT2ANGLE( delta[YAW] );

	// visée : ce que pointe la main, puis la direction depuis l'oeil (c'est de là que le serveur tire)
	CG_VR_PlayerEye( eye );
	CG_VR_HeadPosition( eye, bodyYaw, ps->POVnum, headPos );
	CG_VR_HandPose( &vrs.state.aim, vrs.state.aimValid != 0, headPos, bodyYaw, hand, handAxis );

	VectorMA( hand, VR_AIM_RANGE, &handAxis[0], end );
	CG_Trace( &trace, hand, vec3_origin, vec3_origin, end, ps->POVnum, MASK_SHOT );
	VectorSubtract( trace.endpos, eye, v );
	if( trace.startsolid || VectorLength( v ) < 32 || DotProduct( v, &handAxis[0] ) <= 0 )
		VectorCopy( &handAxis[0], dir );
	else
		VectorCopy( v, dir );

	VecToAngles( dir, aim );
	aim[PITCH] = AngleNormalize180( aim[PITCH] );
	clamp( aim[PITCH], -89, 89 );
	aim[ROLL] = 0;
	VectorCopy( aim, vrs.aimAngles );

	// cap du déplacement : le regard, ou la main gauche (tirer d'un côté en courant ailleurs)
	const float moveYaw = ( vr_movedir->integer == 1 && vrs.state.leftValid ) ? CG_VR_HeadYaw( &vrs.state.left ) : headYaw;

	// Le moteur avance selon les angles envoyés, et en l'air il ne courbe la trajectoire qu'avec une commande
	// « avant » pure : hors tir on envoie le cap du déplacement (la tête fait office de souris). Gâchette tenue,
	// la visée : le serveur tire avec les angles de la commande qui porte l'attaque.
	if( ( cmd->buttons & BUTTON_ATTACK ) || CG_VR_BladeOnTarget( ps, eye, aim ) )
		vrs.attackTime = cg.realTime;
	// faisceau faible du lasergun : sa courbe part des angles des images passées, il lui faut la visée en continu
	const bool weakBeam = ps->stats[STAT_WEAPON] == WEAP_LASERGUN &&
		GS_FiredefForPlayerState( const_cast<player_state_t *>( ps ), WEAP_LASERGUN )->fire_mode == FIRE_MODE_WEAK;
	vec3_t view;
	if( weakBeam || ( vrs.attackTime && cg.realTime - vrs.attackTime < VR_ATTACK_HOLD ) )
		VectorCopy( aim, view );
	else
	{
		view[PITCH] = vrs.state.head.angles[PITCH];
		clamp( view[PITCH], -89, 89 );
		view[YAW] = bodyYaw + moveYaw;
		view[ROLL] = 0;
	}

	for( int i = 0; i < 3; i++ )
		cmd->angles[i] = ANGLE2SHORT( view[i] ) - delta[i];

	// les sticks sont relatifs au cap du déplacement, le pmove attend des axes relatifs aux angles envoyés
	float f = cmd->forwardmove, s = cmd->sidemove;
	const float rawF = f, rawS = s;
	const bool special = ( cmd->buttons & BUTTON_SPECIAL ) != 0;

	// dash sans direction : vers le cap du déplacement, pas vers où l'on vise ; seulement jusqu'au départ du dash,
	// sinon la poussée ferait marcher tant que la gâchette reste tenue
	if( special && pmtype == PM_NORMAL && !f && !s && !( ps->pmove.pm_flags & PMF_SPECIAL_HELD ) )
		f = 0.1f;

	if( !f && !s && !vr_debug->integer )
		return;

	// En l'air (ou saut tenu), le pmove ne courbe la trajectoire qu'avec une commande d'un seul axe : sans cela un
	// pouce un peu en biais fige la direction. On garde l'axe dominant du STICK, avant rotation vers les angles envoyés.
	const bool airborne = !special && ( cg.predictedGroundEntity == -1 || cmd->upmove > 0 );
	if( airborne && ( f || s ) )
	{
		float cone = vr_aircone->value;
		clamp( cone, 0, 45 );
		const float len = sqrt( f * f + s * s ), slope = tan( DEG2RAD( cone ) );
		if( fabs( s ) <= fabs( f ) * slope )
		{
			f = f > 0 ? len : -len;
			s = 0;
		}
		else if( fabs( f ) <= fabs( s ) * slope )
		{
			s = s > 0 ? len : -len;
			f = 0;
		}
	}

	const float aimOffset = bodyYaw + moveYaw - view[YAW]; // DEG2RAD ne parenthèse pas son argument
	float d = DEG2RAD( aimOffset );
	float nf = f * cos( d ) + s * sin( d );
	float ns = s * cos( d ) - f * sin( d );

	// accélération avant et air control exigent un axe pur quand la main suit à peu près le regard
	float snap = vr_movesnap->value;
	clamp( snap, 0, 30 );
	float limit = sqrt( nf * nf + ns * ns ) * sin( DEG2RAD( snap ) );
	if( fabs( ns ) < limit )
		ns = 0;
	else if( fabs( nf ) < limit )
		nf = 0;

	// PM_Move avance selon le TIERS du tangage sans renormaliser à plat : compenser ce cosinus-là, sinon la
	// diagonale dévie quand l'arme pointe haut ou bas (le dash, lui, utilise un axe aplati)
	if( pmtype == PM_NORMAL && !special )
	{
		const float movePitch = view[PITCH] / 3.0f;
		nf /= cos( DEG2RAD( movePitch ) );
	}

	float m = max( (float)fabs( nf ), (float)fabs( ns ) );
	if( m > 1.0f )
	{
		nf /= m;
		ns /= m;
	}

	cmd->forwardmove = nf;
	cmd->sidemove = ns;

	if( vr_trace->integer && ( rawF || rawS ) )
	{
		static unsigned int traceNext;
		if( cg.realTime >= traceNext )
		{
			traceNext = cg.realTime + 250;
			const float *vel = ps->pmove.velocity;
			CG_Printf( "vrtrace sol %d saut %d mode %d tete %.0f gauche %.0f ok %d cap %.0f envoye %.0f vitesse %.0f direction %.0f stick %.2f %.2f cmd %.2f %.2f\n",
				cg.predictedGroundEntity != -1, cmd->upmove > 0, vr_movedir->integer, headYaw,
				vrs.state.leftValid ? CG_VR_HeadYaw( &vrs.state.left ) : 0.0f, vrs.state.leftValid != 0, bodyYaw, view[YAW],
				sqrt( vel[0] * vel[0] + vel[1] * vel[1] ), RAD2DEG( atan2( vel[1], vel[0] ) ), rawS, rawF, ns, nf );
		}
	}

	if( vr_debug->integer )
	{
		static unsigned int next;
		if( cg.realTime >= next )
		{
			next = cg.realTime + 500;
			vec4_t sticks;
			trap_IN_GetThumbsticks( sticks );
			CG_Printf( "vrdebug pos %.0f %.0f %.0f vel %.0f cap %.1f tete %.1f visee %.1f %.1f avance %.2f cote %.2f boutons %d entree %.2f %.2f stick %.2f %.2f\n",
				ps->pmove.origin[0], ps->pmove.origin[1], ps->pmove.origin[2], VectorLength( ps->pmove.velocity ),
				bodyYaw, headYaw, aim[PITCH], aim[YAW], cmd->forwardmove, cmd->sidemove, cmd->buttons, rawF, rawS, sticks[0], sticks[1] );
		}
	}
}

/*
* CG_VR_SetupView
*
* Vue à la tête du joueur. view->origin et view->angles contiennent la vue calculée par le jeu.
*/
void CG_VR_SetupView( cg_viewdef_t *view )
{
	vec3_t eye;
	float turn, yaw;

	if( !CG_VR_Active() )
		return;

	turn = ( vrs.turnFrame == cg.frameCount ) ? vrs.turnYaw : vrs.state.turnYaw;

	if( view->type == VIEWDEF_PLAYERVIEW )
	{
		if( CG_VR_OwnPlayer() )
			vrs.viewDelta = cg.predictedPlayerState.pmove.delta_angles[YAW];
		// le cap du corps et le delta doivent venir de la même commande : mort ou gelé, le serveur change le delta
		// à chaque snapshot et cl.viewangles n'est compensé qu'après le rendu (la vue tressautait à 20 Hz)
		yaw = turn + SHORT2ANGLE( vrs.aligned ? vrs.alignDelta : vrs.viewDelta );
	}
	else
	{
		yaw = view->angles[YAW];	// caméra imposée
	}

	vrs.bodyYaw = yaw;

	VectorCopy( view->origin, eye );
	CG_VR_HeadPosition( eye, yaw, view->POVent, view->origin );
	VectorCopy( view->origin, vrs.headPos );

	CG_VR_AxisYaw( vrs.state.head.axis, yaw, vrs.headAxis );

	view->angles[PITCH] = vrs.state.head.angles[PITCH];
	view->angles[YAW] = anglemod( vrs.state.head.angles[YAW] + yaw );
	view->angles[ROLL] = vrs.state.head.angles[ROLL];
	// vr_debug 2 : une ligne par image (tests de mouvement : cap de la vue, vitesse, direction)
	if( vr_debug->integer >= 2 && view->type == VIEWDEF_PLAYERVIEW )
	{
		const player_state_t *ps = &cg.predictedPlayerState;
		const float vx = ps->pmove.velocity[0], vy = ps->pmove.velocity[1];
		CG_Printf( "vrframe %u %d %.2f %.0f %.0f %.0f %.0f %.0f %.0f %.0f\n", cg.frameCount, ps->pmove.pm_type, anglemod( yaw ),
			sqrt( vx * vx + vy * vy ), ps->pmove.origin[0], ps->pmove.origin[1],
			AngleNormalize180( ps->viewangles[PITCH] ), ps->pmove.origin[2], vx, vy );
	}

	Matrix3_Copy( vrs.headAxis, view->axis );
	VectorInverse( &view->axis[AXIS_RIGHT] );

	// champ symétrique englobant les deux yeux (visibilité et LOD)
	float tx = 0, ty = 0;
	for( int i = 0; i < 2; i++ )
	{
		const float *t = vrs.state.eye[i].tan;
		tx = max( tx, max( -t[0], t[1] ) );
		ty = max( ty, max( t[2], -t[3] ) );
	}
	if( tx > 0 && ty > 0 )
	{
		view->refdef.fov_x = 2.0f * RAD2DEG( atan( tx ) ) + 4.0f;
		view->refdef.fov_y = 2.0f * RAD2DEG( atan( ty ) ) + 4.0f;
		view->fracDistFOV = tan( DEG2RAD( view->refdef.fov_x ) * 0.5f );
	}
}

/*
* CG_VR_SetupRefdef
*
* Yeux dans le monde pour ref_gl ; rd->vieworg et rd->rdflags sont déjà remplis.
*/
void CG_VR_SetupRefdef( refdef_t *rd )
{
	if( !CG_VR_Active() )
		return;

	rd->rdflags |= RDF_VR;
	rd->colorCorrection = NULL;
	Matrix3_Copy( vrs.headAxis, rd->viewaxis );

	for( int i = 0; i < 2; i++ )
	{
		const vr_eye_t *eye = &vrs.state.eye[i];
		vec3_t rel, offset;

		VectorSubtract( eye->pose.origin, vrs.state.head.origin, rel );
		CG_VR_RotateYaw( rel, vrs.bodyYaw, offset );
		VectorAdd( rd->vieworg, offset, rd->vrEyes[i].vieworg );
		CG_VR_AxisYaw( eye->pose.axis, vrs.bodyYaw, rd->vrEyes[i].viewaxis );
		for( int k = 0; k < 4; k++ )
			rd->vrEyes[i].tan[k] = eye->tan[k];
	}
}

/*
* CG_VR_PlaceViewWeapon
*
* L'arme dans la main droite, canon le long du rayon de visée. Le modèle "main" ne porte que
* tag_weapon : on compense sa pose de repos, les animations (recul, changement) restent visibles.
*/
void CG_VR_PlaceViewWeapon( cg_viewweapon_t *viewweapon )
{
	entity_t *ent = &viewweapon->ent;
	weaponinfo_t *weaponInfo = CG_GetWeaponInfo( viewweapon->weapon );
	orientation_t rest, *source = &viewweapon->projectionSource;
	vec3_t grip, aimOrigin;
	mat3_t aimAxis, gripAxis;
	int i;

	float scale = vr_gunscale->value;
	clamp( scale, 0.1f, 2.0f );

	CG_VR_HandPose( &vrs.state.aim, vrs.state.aimValid != 0, vrs.headPos, vrs.bodyYaw, aimOrigin, aimAxis );
	if( vrs.state.gripValid )
		CG_VR_HandPose( &vrs.state.grip, true, vrs.headPos, vrs.bodyYaw, grip, gripAxis );
	else
		VectorCopy( aimOrigin, grip );

	VectorMA( grip, vr_gunx->value, &aimAxis[0], grip );
	VectorMA( grip, -vr_guny->value, &aimAxis[3], grip );
	VectorMA( grip, vr_gunz->value, &aimAxis[6], grip );

	ent->scale = scale;
	Matrix3_Copy( aimAxis, ent->axis );
	VectorCopy( grip, ent->origin );

	entity_t pose = *ent;
	pose.frame = pose.oldframe = 0;
	pose.backlerp = 0;
	if( CG_GrabTag( &rest, &pose, "tag_weapon" ) )
	{
		mat3_t inverse;

		Matrix3_Transpose( rest.axis, inverse );
		Matrix3_Multiply( inverse, aimAxis, ent->axis );
		for( i = 0; i < 3; i++ )
			VectorMA( ent->origin, -rest.origin[i] * scale, &ent->axis[i*3], ent->origin );
	}

	// bouche du canon : départ des faisceaux, traçantes et projectiles
	VectorCopy( grip, source->origin );
	for( i = 0; i < 3; i++ )
		VectorMA( source->origin, weaponInfo->tag_projectionsource.origin[i] * scale, &aimAxis[i*3], source->origin );
	Matrix3_Copy( aimAxis, source->axis );
}

/*
* CG_VR_AddCrosshair
*
* Point d'impact réel du tir (depuis l'oeil, angles envoyés), à taille apparente constante.
*/
void CG_VR_AddCrosshair( void )
{
	const player_state_t *ps = &cg.predictedPlayerState;
	vec3_t eye, dir, end;
	trace_t trace;
	entity_t ent;

	if( !CG_VR_Active() || vr_crosshair->value <= 0 || !CG_VR_OwnPlayer() )
		return;
	if( ps->pmove.pm_type != PM_NORMAL || ps->stats[STAT_HEALTH] <= 0 || ps->stats[STAT_WEAPON] == WEAP_NONE )
		return;

	CG_VR_PlayerEye( eye );
	AngleVectors( vrs.aimAngles, dir, NULL, NULL ); // ps->viewangles porte le cap du déplacement hors tir
	VectorMA( eye, VR_AIM_RANGE, dir, end );
	CG_Trace( &trace, eye, vec3_origin, vec3_origin, end, ps->POVnum, MASK_SHOT );

	memset( &ent, 0, sizeof( ent ) );
	ent.rtype = RT_SPRITE;
	ent.renderfx = RF_NOSHADOW|RF_FULLBRIGHT|RF_NODEPTHTEST;
	ent.customShader = cgs.shaderWhite;
	ent.scale = 1.0f;
	Matrix3_Copy( axis_identity, ent.axis );
	VectorMA( trace.endpos, -2, dir, ent.origin );
	VectorCopy( ent.origin, ent.origin2 );
	ent.radius = Distance( vrs.headPos, ent.origin ) * tan( DEG2RAD( vr_crosshair->value ) * 0.5f );

	int color = COM_ReadColorRGBString( cg_crosshair_color->string );
	if( color == -1 )
		Vector4Set( ent.shaderRGBA, 255, 255, 255, 255 );
	else
		Vector4Set( ent.shaderRGBA, COLOR_R( color ), COLOR_G( color ), COLOR_B( color ), 255 );

	RF_AddEntityToScene( &ent );
}

/*
* CG_VR_AutoJoin
*
* Rejoint la partie sans passer par le menu spectateur, une seule fois par carte.
* Retourne true tant que le menu de jeu doit rester fermé.
*/
bool CG_VR_AutoJoin( void )
{
	if( !vr_autojoin->integer || vrs.joinDone || cgs.tv || cgs.demoPlaying )
		return false;
	if( cg.firstFrame )
		return true;

	if( !ISREALSPECTATOR() || ( cg.predictedPlayerState.stats[STAT_LAYOUTS] & STAT_LAYOUT_CHALLENGER ) )
	{
		// en jeu ou dans la file : un retour volontaire en spectateur sera respecté
		vrs.joinDone = true;
		cgs.gameMenuRequested = true;
		return true;
	}

	if( vrs.joinTries && cg.realTime - vrs.joinTime < VR_JOIN_DELAY )
		return true;

	if( vrs.joinTries >= VR_JOIN_TRIES )
	{
		vrs.joinDone = true;
		return false;
	}

	trap_Cmd_ExecuteText( EXEC_APPEND, "cmd join\n" );
	vrs.joinTries++;
	vrs.joinTime = cg.realTime;
	return true;
}

// nouveau projectile : mémorise l'écart entre la bouche de l'arme et l'oeil, si c'est le nôtre
void CG_VR_NewProjectile( centity_t *cent )
{
	vec3_t eye;

	VectorClear( cent->linearProjectileViewerSource );

	if( !CG_VR_Active() || cent->current.solid == SOLID_BMODEL || !ISVIEWERENTITY( cent->current.ownerNum ) )
		return;

	CG_VR_PlayerEye( eye );
	VectorSubtract( cg.weapon.projectionSource.origin, eye, cent->linearProjectileViewerSource );
	if( VectorLength( cent->linearProjectileViewerSource ) > 96 )
		VectorClear( cent->linearProjectileViewerSource );
}

// le projectile part visuellement de l'arme puis rejoint sa vraie trajectoire
void CG_VR_OffsetProjectile( const centity_t *cent, vec3_t origin )
{
	if( !CG_VR_Active() || cent->current.solid == SOLID_BMODEL )
		return;

	float frac = 1.0f - Distance( cent->current.origin, cent->current.origin2 ) / VR_PROJ_FADE;
	if( frac > 0 )
		VectorMA( origin, min( frac, 1.0f ), cent->linearProjectileViewerSource, origin );
}

#else // !WF_VR

bool CG_VR_Active( void ) { return false; }
void CG_VR_Init( void ) {}
void CG_VR_Frame( void ) {}
void CG_VR_ModifyCmd( usercmd_t *cmd, vec3_t viewangles ) {}
void CG_VR_SetupView( cg_viewdef_t *view ) {}
void CG_VR_SetupRefdef( refdef_t *rd ) {}
void CG_VR_PlaceViewWeapon( cg_viewweapon_t *viewweapon ) {}
void CG_VR_AddCrosshair( void ) {}
bool CG_VR_AutoJoin( void ) { return false; }
void CG_VR_NewProjectile( centity_t *cent ) {}
void CG_VR_OffsetProjectile( const centity_t *cent, vec3_t origin ) {}

#endif
