/*
 * Warfork VR - manettes Touch : actions OpenXR, touches du moteur, rotation, curseur des menus.
 */
#ifdef WF_VR

#include "vr_local.h"

/* boutons physiques */
enum {
	B_RTRIGGER, B_LTRIGGER, B_LGRIP, B_RGRIP, B_A, B_B, B_X, B_Y, B_MENU,
	B_RCLICK, B_LCLICK, B_STICKUP, B_STICKDOWN, B_COUNT
};

/* actions OpenXR */
enum {
	A_AIM, A_GRIPPOSE, A_HAPTIC, A_LSTICK, A_RSTICK, A_LTRIGGER, A_RTRIGGER, A_LGRIP, A_RGRIP,
	A_A, A_B, A_X, A_Y, A_MENU, A_LCLICK, A_RCLICK, A_LEFTAIM, A_COUNT
};

static const struct {
	const char *name;
	XrActionType type;
	const char *path;
} vr_actionDefs[A_COUNT] = {
	{ "aim_pose", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/right/input/aim/pose" },
	{ "grip_pose", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/right/input/grip/pose" },
	{ "haptic", XR_ACTION_TYPE_VIBRATION_OUTPUT, "/user/hand/right/output/haptic" },
	{ "move", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/left/input/thumbstick" },
	{ "turn", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/right/input/thumbstick" },
	{ "left_trigger", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/trigger/value" },
	{ "right_trigger", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/trigger/value" },
	{ "left_grip", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/squeeze/value" },
	{ "right_grip", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/squeeze/value" },
	{ "button_a", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/a/click" },
	{ "button_b", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/b/click" },
	{ "button_x", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/x/click" },
	{ "button_y", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/y/click" },
	{ "menu", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/menu/click" },
	{ "left_stick_click", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/thumbstick/click" },
	{ "right_stick_click", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/thumbstick/click" },
	{ "left_aim_pose", XR_ACTION_TYPE_POSE_INPUT, "/user/hand/left/input/aim/pose" },
};

static struct {
	XrActionSet set;
	XrAction action[A_COUNT];
	XrSpace aimSpace, gripSpace, leftSpace;
	XrSession session;

	XrPosef aim, grip, left;
	bool aimValid, gripValid, leftValid;
	XrVector2f lstick, rstick;
	bool down[B_COUNT];     /* état physique courant */
	bool prev[B_COUNT];     /* état déjà traité par VR_Commands */
	int held[B_COUNT];      /* touche moteur enfoncée par ce bouton */
	bool snapArmed;         /* cran de rotation possible au prochain coup de stick */
	bool turnLock;          /* après un cran : stick au centre avant de tourner en continu */
	bool wasNotch;          /* rotation par crans à l'image précédente */
} in = { .aim = { { 0, 0, 0, 1 }, { 0, 0, 0 } }, .grip = { { 0, 0, 0, 1 }, { 0, 0, 0 } }, .left = { { 0, 0, 0, 1 }, { 0, 0, 0 } }, .snapArmed = true };

static cvar_t *vr_turnspeed, *vr_snapturn, *vr_haptics;

bool VR_InputInit( XrInstance instance )
{
	XrActionSetCreateInfo setInfo = { XR_TYPE_ACTION_SET_CREATE_INFO };
	XrActionSuggestedBinding bindings[A_COUNT];
	XrInteractionProfileSuggestedBinding suggest = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
	int i;

	strcpy( setInfo.actionSetName, "gameplay" );
	strcpy( setInfo.localizedActionSetName, "Jeu" );
	if( !VR_Check( xrCreateActionSet( instance, &setInfo, &in.set ), "xrCreateActionSet" ) )
		return false;

	for( i = 0; i < A_COUNT; i++ ) {
		XrActionCreateInfo info = { XR_TYPE_ACTION_CREATE_INFO };
		strcpy( info.actionName, vr_actionDefs[i].name );
		strcpy( info.localizedActionName, vr_actionDefs[i].name );
		info.actionType = vr_actionDefs[i].type;
		if( !VR_Check( xrCreateAction( in.set, &info, &in.action[i] ), vr_actionDefs[i].name ) )
			return false;
		bindings[i].action = in.action[i];
		xrStringToPath( instance, vr_actionDefs[i].path, &bindings[i].binding );
	}

	xrStringToPath( instance, "/interaction_profiles/oculus/touch_controller", &suggest.interactionProfile );
	suggest.suggestedBindings = bindings;
	suggest.countSuggestedBindings = A_COUNT;
	return VR_Check( xrSuggestInteractionProfileBindings( instance, &suggest ), "bindings Touch" );
}

bool VR_InputAttach( XrInstance instance, XrSession session )
{
	XrSessionActionSetsAttachInfo attach = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
	XrActionSpaceCreateInfo space = { XR_TYPE_ACTION_SPACE_CREATE_INFO };

	if( in.set == XR_NULL_HANDLE )
		return false;
	attach.countActionSets = 1;
	attach.actionSets = &in.set;
	if( !VR_Check( xrAttachSessionActionSets( session, &attach ), "xrAttachSessionActionSets" ) )
		return false;
	space.poseInActionSpace.orientation.w = 1;
	space.action = in.action[A_AIM];
	VR_Check( xrCreateActionSpace( session, &space, &in.aimSpace ), "espace aim" );
	space.action = in.action[A_GRIPPOSE];
	VR_Check( xrCreateActionSpace( session, &space, &in.gripSpace ), "espace grip" );
	space.action = in.action[A_LEFTAIM];
	VR_Check( xrCreateActionSpace( session, &space, &in.leftSpace ), "espace main gauche" );
	in.session = session;
	return true;
}

void VR_InputDetach( void )
{
	/* les espaces sont détruits avec la session */
	in.session = XR_NULL_HANDLE;
	in.aimSpace = in.gripSpace = in.leftSpace = XR_NULL_HANDLE;
	VR_InputClear();
}

void VR_InputShutdown( void )
{
	if( in.set != XR_NULL_HANDLE )
		xrDestroyActionSet( in.set );
	in.set = XR_NULL_HANDLE;
}

void VR_InputClear( void )
{
	memset( in.down, 0, sizeof( in.down ) );
	memset( &in.lstick, 0, sizeof( in.lstick ) );
	memset( &in.rstick, 0, sizeof( in.rstick ) );
	in.aimValid = in.gripValid = in.leftValid = false;
}

static float VR_Float( int a )
{
	XrActionStateGetInfo get = { XR_TYPE_ACTION_STATE_GET_INFO };
	XrActionStateFloat state = { XR_TYPE_ACTION_STATE_FLOAT };
	get.action = in.action[a];
	if( XR_FAILED( xrGetActionStateFloat( in.session, &get, &state ) ) || !state.isActive )
		return 0;
	return state.currentState;
}

static bool VR_Bool( int a )
{
	XrActionStateGetInfo get = { XR_TYPE_ACTION_STATE_GET_INFO };
	XrActionStateBoolean state = { XR_TYPE_ACTION_STATE_BOOLEAN };
	get.action = in.action[a];
	if( XR_FAILED( xrGetActionStateBoolean( in.session, &get, &state ) ) || !state.isActive )
		return false;
	return state.currentState;
}

static XrVector2f VR_Stick( int a )
{
	XrActionStateGetInfo get = { XR_TYPE_ACTION_STATE_GET_INFO };
	XrActionStateVector2f state = { XR_TYPE_ACTION_STATE_VECTOR2F };
	XrVector2f zero = { 0, 0 };
	get.action = in.action[a];
	if( XR_FAILED( xrGetActionStateVector2f( in.session, &get, &state ) ) || !state.isActive )
		return zero;
	return state.currentState;
}

/* boutons réglables (page "VR controls") : touche du moteur envoyée en jeu, cvar qui porte la commande, défaut.
   En menu, gâchette droite = clic, B / Y / menu = retour, stick droit = défilement : non réglables, pour ne
   jamais s'enfermer. */
static const struct {
	int button, key;
	const char *cvar, *def;
} vr_buttons[] = {
	{ B_RTRIGGER, K_RTRIGGER, "vr_btn_rtrigger", "+attack" },
	{ B_LTRIGGER, K_LTRIGGER, "vr_btn_ltrigger", "+special" },
	{ B_RGRIP, K_RSHOULDER, "vr_btn_rgrip", "+moveup" },
	{ B_LGRIP, K_LSHOULDER, "vr_btn_lgrip", "+vr_quarterturn" },
	{ B_A, K_A_BUTTON, "vr_btn_a", "+moveup" },
	{ B_B, K_B_BUTTON, "vr_btn_b", "+movedown" },
	{ B_X, K_X_BUTTON, "vr_btn_x", "+scores" },
	{ B_Y, K_Y_BUTTON, "vr_btn_y", "weapnext" },
	{ B_LCLICK, K_LSTICK, "vr_btn_lstick", "vr_turnaround" },
	{ B_RCLICK, K_RSTICK, "vr_btn_rstick", "none" },
	{ B_STICKUP, K_DPAD_UP, "vr_btn_stickup", "none" },
	{ B_STICKDOWN, K_DPAD_DOWN, "vr_btn_stickdown", "none" },
};
#define VR_BUTTONS ( (int)( sizeof( vr_buttons ) / sizeof( vr_buttons[0] ) ) )

static cvar_t *vr_buttonCvar[VR_BUTTONS];
static cvar_t *vr_turnmode, *vr_swapsticks;

static void VR_LocatePose( XrSpace space, XrSpace base, XrTime time, XrPosef *pose, bool *valid )
{
	XrSpaceLocation loc = { XR_TYPE_SPACE_LOCATION };
	const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
	*valid = false;
	if( space == XR_NULL_HANDLE || XR_FAILED( xrLocateSpace( space, base, time, &loc ) ) )
		return;
	if( ( loc.locationFlags & need ) != need )
		return;
	*pose = loc.pose;
	*valid = true;
}

void VR_InputSync( XrSession session, XrSpace space, XrTime time )
{
	XrActiveActionSet active = { 0 };
	XrActionsSyncInfo sync = { XR_TYPE_ACTIONS_SYNC_INFO };
	float v;

	if( in.session != session )
		return;
	active.actionSet = in.set;
	sync.countActiveActionSets = 1;
	sync.activeActionSets = &active;
	/* sans le focus (menu système) : tout relâché */
	if( xrSyncActions( session, &sync ) != XR_SUCCESS ) {
		VR_InputClear();
		return;
	}

	VR_LocatePose( in.aimSpace, space, time, &in.aim, &in.aimValid );
	VR_LocatePose( in.gripSpace, space, time, &in.grip, &in.gripValid );
	VR_LocatePose( in.leftSpace, space, time, &in.left, &in.leftValid );
	/* lstick = déplacement, rstick = rotation (inversables) */
	const bool swap = vr_swapsticks && vr_swapsticks->integer;
	in.lstick = VR_Stick( swap ? A_RSTICK : A_LSTICK );
	in.rstick = VR_Stick( swap ? A_LSTICK : A_RSTICK );

	/* hystérésis sur les analogiques */
	v = VR_Float( A_RTRIGGER );
	in.down[B_RTRIGGER] = v > ( in.down[B_RTRIGGER] ? 0.35f : 0.55f );
	v = VR_Float( A_LTRIGGER );
	in.down[B_LTRIGGER] = v > ( in.down[B_LTRIGGER] ? 0.35f : 0.55f );
	v = VR_Float( A_LGRIP );
	in.down[B_LGRIP] = v > ( in.down[B_LGRIP] ? 0.4f : 0.6f );
	v = VR_Float( A_RGRIP );
	in.down[B_RGRIP] = v > ( in.down[B_RGRIP] ? 0.4f : 0.6f );

	in.down[B_A] = VR_Bool( A_A );
	in.down[B_B] = VR_Bool( A_B );
	in.down[B_X] = VR_Bool( A_X );
	in.down[B_Y] = VR_Bool( A_Y );
	in.down[B_MENU] = VR_Bool( A_MENU );
	in.down[B_LCLICK] = VR_Bool( A_LCLICK );
	in.down[B_RCLICK] = VR_Bool( A_RCLICK );

	/* haut/bas du stick de rotation seulement s'il est franchement vertical */
	v = fabsf( in.rstick.x ) * 1.5f;
	in.down[B_STICKUP] = in.down[B_STICKUP] ? in.rstick.y > 0.35f : ( in.rstick.y > 0.75f && in.rstick.y > v );
	in.down[B_STICKDOWN] = in.down[B_STICKDOWN] ? in.rstick.y < -0.35f : ( in.rstick.y < -0.75f && -in.rstick.y > v );
}

void VR_InputPoses( XrPosef *aim, bool *aimValid, XrPosef *grip, bool *gripValid, XrPosef *left, bool *leftValid )
{
	*aim = in.aim;
	*aimValid = in.aimValid;
	*grip = in.grip;
	*gripValid = in.gripValid;
	*left = in.left;
	*leftValid = in.leftValid;
}

static void VR_Haptic( float amplitude, int msec )
{
	XrHapticActionInfo info = { XR_TYPE_HAPTIC_ACTION_INFO };
	XrHapticVibration vib = { XR_TYPE_HAPTIC_VIBRATION };
	if( in.session == XR_NULL_HANDLE || !vr_haptics->integer )
		return;
	info.action = in.action[A_HAPTIC];
	vib.amplitude = amplitude;
	vib.duration = (XrDuration)msec * 1000000;
	vib.frequency = XR_FREQUENCY_UNSPECIFIED;
	xrApplyHapticFeedback( in.session, &info, (const XrHapticBaseHeader *)&vib );
}

/* commandes réglables propres à la VR */
static void VR_TurnAround_f( void )
{
	cl.viewangles[YAW] = anglemod( cl.viewangles[YAW] + 180 );
}

static void VR_Recenter_f( void )
{
	VR_Recenter();
}

/* bouton "Reset controls" de la page des commandes : boutons et rotation aux valeurs d'origine */
static void VR_ControlsReset_f( void )
{
	static const char *const settings[][2] = {
		{ "vr_turnmode", "0" }, { "vr_snapturn", "90" }, { "vr_turnspeed", "200" }, { "vr_swapsticks", "0" },
		{ "vr_haptics", "1" }, { "vr_movedir", "0" },
	};
	int i;

	for( i = 0; i < VR_BUTTONS; i++ )
		Cvar_ForceSet( vr_buttons[i].cvar, vr_buttons[i].def );
	for( i = 0; i < (int)( sizeof( settings ) / sizeof( settings[0] ) ); i++ )
		Cvar_ForceSet( settings[i][0], settings[i][1] );
}

/* "+vr_quarterturn" : rien à faire à l'appui, VR_ApplyTurn regarde si un bouton qui la porte est tenu */
static void VR_Nothing_f( void )
{
}

/* un bouton portant cette commande est-il tenu ? */
static bool VR_Held( const char *command )
{
	int i;

	for( i = 0; i < VR_BUTTONS; i++ ) {
		const char *bind;
		if( in.down[vr_buttons[i].button] && ( bind = Key_GetBindingBuf( vr_buttons[i].key ) ) != NULL
				&& !Q_stricmp( bind, command ) )
			return true;
	}
	return false;
}

/* cvars -> binds du moteur ; une touche tenue garde l'ancienne commande jusqu'au relâchement */
static void VR_ApplyBinds( bool all )
{
	int i;

	for( i = 0; i < VR_BUTTONS; i++ ) {
		cvar_t *c = vr_buttonCvar[i];
		if( ( !all && !c->modified ) || Key_IsDown( vr_buttons[i].key ) )
			continue;
		c->modified = false;
		Key_SetBinding( vr_buttons[i].key, !c->string[0] || !Q_stricmp( c->string, "none" ) ? NULL : c->string );
	}
}

/* cvars VR, posées au premier passage : les configs sont alors exécutés (vr_binds est archivé avec eux) */
static void VR_FirstRun( void )
{
	static bool done;
	cvar_t *version;
	int i;

	if( done )
		return;
	done = true;
	vr_turnspeed = Cvar_Get( "vr_turnspeed", "200", CVAR_ARCHIVE );
	/* rotation au stick : 0 = continue (crans avec le bouton "quart de tour" tenu), 1 = l'inverse */
	vr_turnmode = Cvar_Get( "vr_turnmode", "0", CVAR_ARCHIVE );
	vr_snapturn = Cvar_Get( "vr_snapturn", "90", CVAR_ARCHIVE ); /* angle d'un cran, 0 = aucun */
	vr_swapsticks = Cvar_Get( "vr_swapsticks", "0", CVAR_ARCHIVE );
	vr_haptics = Cvar_Get( "vr_haptics", "1", CVAR_ARCHIVE );
	Cmd_AddCommand( "vr_turnaround", VR_TurnAround_f );
	Cmd_AddCommand( "vr_recenter", VR_Recenter_f );
	Cmd_AddCommand( "vr_controls_reset", VR_ControlsReset_f );
	Cmd_AddCommand( "+vr_quarterturn", VR_Nothing_f );
	Cmd_AddCommand( "-vr_quarterturn", VR_Nothing_f );
	for( i = 0; i < VR_BUTTONS; i++ )
		vr_buttonCvar[i] = Cvar_Get( vr_buttons[i].cvar, vr_buttons[i].def, CVAR_ARCHIVE );
	VR_DisplayDefaults();

	version = Cvar_Get( "vr_binds", "0", CVAR_ARCHIVE );
	if( version->integer < 2 ) {
		/* default.cfg pose des réglages de manette de salon ; stick de déplacement : course dès mi-course */
		Cbuf_ExecuteText( EXEC_APPEND,
			"set cg_gamepad_moveThres \"0.15\"\n"
			"set cg_gamepad_runThres \"0.6\"\n"
			"set cg_gamepad_strafeThres \"0.15\"\n"
			"set cg_gamepad_strafeRunThres \"0.6\"\n"
			"set cg_gamepad_swapSticks \"0\"\n" );
	}
	if( version->integer < 3 )
		Cvar_ForceSet( "vr_snapturn", "90" );
	Cvar_ForceSet( "vr_binds", "4" );
	/* v4 : les boutons viennent des cvars vr_btn_*, appliquées à chaque démarrage par-dessus config.cfg */
	VR_ApplyBinds( true );
}

static int VR_KeyFor( int button, bool menu )
{
	int i;

	if( button == B_MENU )
		return K_ESCAPE;
	if( menu ) {
		switch( button ) {
		case B_RTRIGGER: return K_MOUSE1;
		case B_B: return K_ESCAPE;
		case B_STICKUP: return K_MWHEELUP;	/* défilement des menus */
		case B_STICKDOWN: return K_MWHEELDOWN;
		case B_LCLICK: case B_RCLICK: return 0;
		}
	}
	if( button == B_Y && cls.key_dest != key_game )
		return K_ESCAPE;
	for( i = 0; i < VR_BUTTONS; i++ ) {
		if( vr_buttons[i].button != button )
			continue;
		/* les sticks ne sont des boutons qu'en jeu */
		if( cls.key_dest != key_game && ( button == B_STICKUP || button == B_STICKDOWN ) )
			return 0;
		return vr_buttons[i].key;
	}
	return 0;
}

void VR_Commands( void )
{
	bool menu;
	unsigned int time;
	int i;

	if( !VID_RefreshIsActive() )
		return;
	VR_FirstRun();
	VR_ApplyBinds( false );
	time = Sys_Milliseconds();

	/* curseur avant les clics : le clic tombe là où on vise */
	if( cls.key_dest == key_menu && in.aimValid && VR_SessionRunning() ) {
		float u, v;
		if( VR_HudRay( &in.aim, &u, &v ) ) {
			CL_MouseSet( (int)( u * ( viddef.width - 1 ) ), (int)( v * ( viddef.height - 1 ) ), true );
			if( in.down[B_RTRIGGER] && !in.prev[B_RTRIGGER] && Cvar_Value( "vr_debug" ) )
				Com_Printf( "vrdebug clic menu %d %d\n", (int)( u * ( viddef.width - 1 ) ), (int)( v * ( viddef.height - 1 ) ) );
		}
	}

	for( i = 0; i < B_COUNT; i++ ) {
		bool down = in.down[i];
		int key;
		const char *bind;

		if( down == in.prev[i] )
			continue;
		in.prev[i] = down;

		if( !down ) {
			key = in.held[i];
			in.held[i] = 0;
			/* déjà relâchée si la destination des touches a changé entre-temps */
			if( key && Key_IsDown( key ) ) {
				if( key == K_MOUSE1 )
					Key_MouseEvent( key, false, time );
				else
					Key_Event( key, false, time );
			}
			continue;
		}

		menu = ( cls.key_dest == key_menu );
		/* en menu, clic du stick gauche : recentrer (en jeu, maintenir le bouton Meta) */
		if( menu && i == B_LCLICK ) {
			VR_Recenter();
			continue;
		}
		key = VR_KeyFor( i, menu );
		if( Cvar_Value( "vr_debug" ) )
			Com_Printf( "vrdebug bouton %d touche %d destination %d\n", i, key, cls.key_dest );
		if( !key )
			continue;
		if( key == K_ESCAPE || key == K_MWHEELUP || key == K_MWHEELDOWN ) {
			Key_Event( key, true, time );
			Key_Event( key, false, time );
			continue;
		}
		in.held[i] = key;
		if( key == K_MOUSE1 )
			Key_MouseEvent( key, true, time );
		else
			Key_Event( key, true, time );
		bind = menu ? NULL : Key_GetBindingBuf( key );
		if( bind && !Q_stricmp( bind, "+attack" ) && cls.state == CA_ACTIVE )
			VR_Haptic( 0.5f, 30 );
	}
}

void VR_ApplyTurn( float *viewangles, float frametime )
{
	float x = in.rstick.x, y = in.rstick.y, ax = fabsf( x );

	if( !VR_SessionRunning() || !vr_turnspeed )
		return;
	/* cap seul : le tangage vient de la tête et de la manette */
	viewangles[PITCH] = 0;
	viewangles[ROLL] = 0;
	if( cls.key_dest != key_game )
		return;

	const bool notch = vr_snapturn->value > 0 && ( ( vr_turnmode->integer == 1 ) != VR_Held( "+vr_quarterturn" ) );

	if( ax < 0.4f ) {
		in.snapArmed = true;
		in.turnLock = false;
	} else if( !notch ) {
		in.snapArmed = false;
	}
	/* bouton pris alors que le stick part à peine : le cran reste possible */
	if( notch && !in.wasNotch && ax < 0.7f )
		in.snapArmed = true;
	in.wasNotch = notch;

	if( notch ) {
		if( in.snapArmed && ax > 0.7f && ax > fabsf( y ) ) {
			in.snapArmed = false;
			in.turnLock = true;
			viewangles[YAW] -= x > 0 ? vr_snapturn->value : -vr_snapturn->value;
		}
	} else if( !in.turnLock && ax > 0.2f ) {
		float amount = ( ax - 0.2f ) / 0.75f;
		if( amount > 1 )
			amount = 1;
		viewangles[YAW] -= ( x > 0 ? amount : -amount ) * vr_turnspeed->value * frametime;
	}
	viewangles[YAW] = anglemod( viewangles[YAW] );
}

bool VR_GetThumbsticks( float sticks[4] )
{
	float x = in.lstick.x, y = in.lstick.y, len;

	sticks[0] = sticks[1] = sticks[2] = sticks[3] = 0;
	if( !VR_SessionRunning() )
		return false;
	len = sqrtf( x * x + y * y );
	if( len > 0.12f ) {
		sticks[0] = x;
		sticks[1] = -y; /* bas positif */
	}
	return true;
}

#endif // WF_VR
