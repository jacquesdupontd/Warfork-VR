/*
 * Warfork VR - instance, session, swapchains, boucle d'image et poses OpenXR.
 */
#ifdef WF_VR

#ifdef __ANDROID__
#include <sys/syscall.h>
#endif
#include "vr_local.h"

#define GL_RGBA8_VR			0x8058
#define GL_SRGB8_ALPHA8_VR	0x8C43

#define MAX_SWAP_IMAGES 8
enum { SC_LEFT, SC_RIGHT, SC_HUD, SC_COUNT };

typedef struct {
	XrSwapchain handle;
	XrSwapchainImageOpenGLESKHR images[MAX_SWAP_IMAGES];
	int width, height;
	bool acquired;
} vr_swapchain_t;

static struct {
	XrInstance instance;
	XrSystemId system;
	bool hasRefreshExt, hasPerfExt, hasThreadExt;
	char headset[16];	/* "quest2", "quest3", "quest3s", "questpro" ; vide sur l'hôte de test */

	XrSession session;
	XrSessionState state;
	bool running, focused;
	bool exiting;                              /* EXITING reçu : ne pas recréer de session */
	XrSpace localSpace, viewSpace, appSpace;   /* appSpace = LOCAL décalé par le recentrage */
	XrPosef spaceOffset;
	int64_t retryTime;

	vr_swapchain_t sc[SC_COUNT];
	int64_t colorFormat;
	int recWidth, recHeight, maxWidth, maxHeight;

	bool frameOpen, shouldRender;
	int renderDepth;
	XrTime displayTime, lastDisplayTime;
	XrTime systemRecenterTime;
	bool wantRecenter, firstRecenterDone;
	int focusedFrames;

	XrPosef head;
	bool headValid, viewsValid;
	XrView views[2];

	/* écran 2D, position en mètres dans appSpace */
	bool hudPlaced, hudFollowing, hudWasMenu;
	float hudYaw;
	XrVector3f hudAnchor;

	/* dernières couches soumises, resservies quand le moteur ne redessine pas */
	bool haveProj, haveHud;
	XrCompositionLayerProjectionView projViews[2];
} vr = { .spaceOffset = { { 0, 0, 0, 1 }, { 0, 0, 0 } }, .head = { { 0, 0, 0, 1 }, { 0, 0, 0 } } };

static cvar_t *vr_worldscale, *vr_resscale, *vr_refresh, *vr_msaa, *vr_huddist, *vr_hudwidth, *vr_uiscale, *vr_trace;

static void VR_Cvars( void )
{
	if( vr_worldscale )
		return;
	vr_worldscale = Cvar_Get( "vr_worldscale", "32", CVAR_ARCHIVE );
	vr_resscale = Cvar_Get( "vr_resscale", "1.0", CVAR_ARCHIVE );
	vr_refresh = Cvar_Get( "vr_refresh", "90", CVAR_ARCHIVE );
	vr_msaa = Cvar_Get( "vr_msaa", "4", CVAR_ARCHIVE );
	vr_huddist = Cvar_Get( "vr_huddist", "2.0", CVAR_ARCHIVE );
	vr_hudwidth = Cvar_Get( "vr_hudwidth", "2.4", CVAR_ARCHIVE );
	vr_uiscale = Cvar_Get( "vr_uiscale", "1.5", CVAR_ARCHIVE );
	vr_trace = Cvar_Get( "vr_trace", "0", 0 );
}

/* réglages d'affichage selon le casque, posés une fois (ensuite ce sont les choix du joueur) */
void VR_DisplayDefaults( void )
{
	cvar_t *version;

	VR_Cvars();
	Cvar_Get( "vr_headset", "", CVAR_READONLY );
	Cvar_ForceSet( "vr_headset", vr.headset );
	version = Cvar_Get( "vr_cfgversion", "0", CVAR_ARCHIVE );
	if( version->integer >= 1 || !vr.headset[0] )
		return;
	const bool quest2 = !strcmp( vr.headset, "quest2" );
	Cvar_ForceSet( "vr_refresh", quest2 ? "90" : "120" );
	Cvar_ForceSet( "vr_resscale", quest2 ? "1.0" : "1.2" );	/* 1.2 = à peu près la définition des écrans */
	Cvar_ForceSet( "r_texturefilter", "8" );
	Cvar_ForceSet( "vr_cfgversion", "1" );
}


/* échelle des menus et de la console sur le panneau : le HUD fait 1080 lignes, l'interface en demande 600 */
float VR_UiScale( void )
{
	VR_Cvars();
	return bound( 1.0f, vr_uiscale->value, 1.8f );
}

/* ------------------------------------------------------------------ instance */

/* nom du casque : "Meta Quest 3S" -> "quest3s" */
static void VR_ReadHeadset( void )
{
	XrSystemProperties props = { XR_TYPE_SYSTEM_PROPERTIES };
	char name[XR_MAX_SYSTEM_NAME_SIZE];
	int i, n = 0;

	if( !VR_Check( xrGetSystemProperties( vr.instance, vr.system, &props ), "xrGetSystemProperties" ) )
		return;
	VRLOG( "casque : %s", props.systemName );
	for( i = 0; i < XR_MAX_SYSTEM_NAME_SIZE && props.systemName[i]; i++ )
		if( props.systemName[i] != ' ' )
			name[n++] = tolower( (unsigned char)props.systemName[i] );
	name[n < XR_MAX_SYSTEM_NAME_SIZE ? n : n - 1] = 0;
	Q_strncpyz( vr.headset, strstr( name, "quest3s" ) ? "quest3s" : strstr( name, "quest3" ) ? "quest3"
		: strstr( name, "quest2" ) ? "quest2" : strstr( name, "questpro" ) ? "questpro" : "", sizeof( vr.headset ) );
}

static bool VR_GetSystem( void )
{
	XrSystemGetInfo info = { XR_TYPE_SYSTEM_GET_INFO };
	if( vr.system != XR_NULL_SYSTEM_ID )
		return true;
	info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
	if( !VR_Check( xrGetSystem( vr.instance, &info, &vr.system ), "xrGetSystem" ) )
		return false;
	VR_ReadHeadset();
	return true;
}

/* instance et système ; platformExt / next : ce que la plateforme ajoute à xrCreateInstance */
static void VR_CreateInstance( const char *platformExt, const void *next )
{
	XrExtensionProperties props[256];
	const char *enabled[8];
	uint32_t count = 0, n = 0, i;

	for( i = 0; i < 256; i++ ) {
		memset( &props[i], 0, sizeof( props[i] ) );
		props[i].type = XR_TYPE_EXTENSION_PROPERTIES;
	}
	if( !VR_Check( xrEnumerateInstanceExtensionProperties( NULL, 256, &count, props ), "extensions" ) )
		return;

	enabled[n++] = XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME;
	enabled[n++] = platformExt;
	for( i = 0; i < count; i++ ) {
		const char *name = props[i].extensionName;
		if( !strcmp( name, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME ) ) {
			vr.hasRefreshExt = true;
			enabled[n++] = XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME;
		} else if( !strcmp( name, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME ) ) {
			vr.hasPerfExt = true;
			enabled[n++] = XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME;
#ifdef __ANDROID__
		} else if( !strcmp( name, XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME ) ) {
			vr.hasThreadExt = true;
			enabled[n++] = XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME;
#endif
		}
	}

	XrInstanceCreateInfo info = { XR_TYPE_INSTANCE_CREATE_INFO };
	info.next = next;
	strcpy( info.applicationInfo.applicationName, "Warfork VR" );
	strcpy( info.applicationInfo.engineName, "qfusion" );
	info.applicationInfo.apiVersion = XR_MAKE_VERSION( 1, 0, 34 );
	info.enabledExtensionCount = n;
	info.enabledExtensionNames = enabled;
	if( !VR_Check( xrCreateInstance( &info, &vr.instance ), "xrCreateInstance" ) ) {
		vr.instance = XR_NULL_HANDLE;
		return;
	}

	VR_GetSystem();
	if( !VR_InputInit( vr.instance ) )
		VRERR( "actions indisponibles" );
}

#ifdef __ANDROID__
void VR_Android_Init( struct android_app *app )
{
	JNIEnv *env = NULL;
	PFN_xrInitializeLoaderKHR initLoader = NULL;

	/* le runtime appelle du Java depuis ce fil */
	( *app->activity->vm )->AttachCurrentThread( app->activity->vm, &env, NULL );

	xrGetInstanceProcAddr( XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction *)&initLoader );
	if( initLoader ) {
		XrLoaderInitInfoAndroidKHR li = { XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR };
		li.applicationVM = app->activity->vm;
		li.applicationContext = app->activity->clazz;
		VR_Check( initLoader( (const XrLoaderInitInfoBaseHeaderKHR *)&li ), "xrInitializeLoaderKHR" );
	}

	XrInstanceCreateInfoAndroidKHR android = { XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR };
	android.applicationVM = app->activity->vm;
	android.applicationActivity = app->activity->clazz;
	VR_CreateInstance( XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, &android );
}
#else
void VR_Host_Init( void )
{
	VR_CreateInstance( XR_MNDX_EGL_ENABLE_EXTENSION_NAME, NULL );
}
#endif

/* ------------------------------------------------------------------ swapchains */

static void VR_DestroySwapchain( vr_swapchain_t *sc )
{
	if( sc->handle != XR_NULL_HANDLE )
		xrDestroySwapchain( sc->handle );
	memset( sc, 0, sizeof( *sc ) );
}

static bool VR_EnsureSwapchain( int index, int width, int height )
{
	vr_swapchain_t *sc = &vr.sc[index];
	XrSwapchainCreateInfo info = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
	uint32_t count = 0, i;

	if( sc->handle != XR_NULL_HANDLE && sc->width == width && sc->height == height )
		return true;
	VR_DestroySwapchain( sc );
	if( index == SC_HUD )
		vr.haveHud = false;
	else
		vr.haveProj = false;

	info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
	info.format = vr.colorFormat;
	info.sampleCount = 1;
	info.width = width;
	info.height = height;
	info.faceCount = 1;
	info.arraySize = 1;
	info.mipCount = 1;
	if( !VR_Check( xrCreateSwapchain( vr.session, &info, &sc->handle ), "xrCreateSwapchain" ) ) {
		sc->handle = XR_NULL_HANDLE;
		return false;
	}
	for( i = 0; i < MAX_SWAP_IMAGES; i++ )
		sc->images[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
	if( !VR_Check( xrEnumerateSwapchainImages( sc->handle, MAX_SWAP_IMAGES, &count,
			(XrSwapchainImageBaseHeader *)sc->images ), "xrEnumerateSwapchainImages" ) ) {
		VR_DestroySwapchain( sc );
		return false;
	}
	sc->width = width;
	sc->height = height;
	VRLOG( "swapchain %d : %dx%d, %u images", index, width, height, count );
	return true;
}

static void VR_ReleaseImages( void )
{
	XrSwapchainImageReleaseInfo info = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
	int i;
	for( i = 0; i < SC_COUNT; i++ ) {
		if( vr.sc[i].acquired ) {
			xrReleaseSwapchainImage( vr.sc[i].handle, &info );
			vr.sc[i].acquired = false;
		}
	}
}

static bool VR_AcquireImage( vr_swapchain_t *sc, unsigned int *tex )
{
	XrSwapchainImageAcquireInfo acquire = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
	XrSwapchainImageWaitInfo wait = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
	uint32_t index = 0;

	wait.timeout = XR_INFINITE_DURATION;
	if( !VR_Check( xrAcquireSwapchainImage( sc->handle, &acquire, &index ), "xrAcquireSwapchainImage" ) )
		return false;
	if( !VR_Check( xrWaitSwapchainImage( sc->handle, &wait ), "xrWaitSwapchainImage" ) )
		return false;
	sc->acquired = true;
	*tex = sc->images[index].image;
	return true;
}

/* ------------------------------------------------------------------ session */

static void VR_CreateAppSpace( void )
{
	XrReferenceSpaceCreateInfo info = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
	if( vr.appSpace != XR_NULL_HANDLE )
		xrDestroySpace( vr.appSpace );
	vr.appSpace = XR_NULL_HANDLE;
	info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
	info.poseInReferenceSpace = vr.spaceOffset;
	VR_Check( xrCreateReferenceSpace( vr.session, &info, &vr.appSpace ), "espace LOCAL" );
	/* les couches gardées pointent l'ancien repère */
	vr.haveProj = vr.haveHud = false;
	vr.hudPlaced = false;
}

static void VR_DestroySession( void )
{
	int i;
	if( vr.session == XR_NULL_HANDLE )
		return;
	VR_ReleaseImages();
	if( vr.frameOpen ) {
		XrFrameEndInfo end = { XR_TYPE_FRAME_END_INFO };
		end.displayTime = vr.displayTime;
		end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
		xrEndFrame( vr.session, &end );
		vr.frameOpen = false;
	}
	VR_InputDetach();
	for( i = 0; i < SC_COUNT; i++ )
		VR_DestroySwapchain( &vr.sc[i] );
	/* la destruction de la session détruit aussi ses espaces */
	xrDestroySession( vr.session );
	vr.session = XR_NULL_HANDLE;
	vr.localSpace = vr.viewSpace = vr.appSpace = XR_NULL_HANDLE;
	vr.state = XR_SESSION_STATE_UNKNOWN;
	vr.running = vr.focused = false;
	vr.headValid = vr.viewsValid = false;
	vr.haveProj = vr.haveHud = false;
	vr.hudPlaced = false;
	vr.systemRecenterTime = 0;
}

static bool VR_CreateSession( void )
{
	void *display = NULL, *config = NULL, *context = NULL;
	PFN_xrGetOpenGLESGraphicsRequirementsKHR getReqs = NULL;
	XrGraphicsRequirementsOpenGLESKHR reqs = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR };
	XrViewConfigurationView conf[2] = { { XR_TYPE_VIEW_CONFIGURATION_VIEW }, { XR_TYPE_VIEW_CONFIGURATION_VIEW } };
	int64_t formats[256]; // le Quest 3 en annonce 72 : un tableau trop petit n'est pas rempli du tout
	uint32_t count = 0, i;

	if( !VR_GetSystem() )
		return false;
	RF_VR_GetEGL( &display, &config, &context );
	if( !display || !context )
		return false;
	VR_Cvars();

	xrGetInstanceProcAddr( vr.instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&getReqs );
	if( !getReqs || !VR_Check( getReqs( vr.instance, vr.system, &reqs ), "exigences GLES" ) )
		return false;

#ifdef __ANDROID__
	XrGraphicsBindingOpenGLESAndroidKHR binding = { XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR };
#else
	XrGraphicsBindingEGLMNDX binding = { XR_TYPE_GRAPHICS_BINDING_EGL_MNDX };
	void *libegl = dlopen( WF_ANGLE_DIR "/libEGL.dylib", RTLD_NOW );
	binding.getProcAddress = libegl ? (PFN_xrEglGetProcAddressMNDX)dlsym( libegl, "eglGetProcAddress" ) : NULL;
#endif
	binding.display = (EGLDisplay)display;
	binding.config = (EGLConfig)config;
	binding.context = (EGLContext)context;

	XrSessionCreateInfo info = { XR_TYPE_SESSION_CREATE_INFO };
	info.next = &binding;
	info.systemId = vr.system;
	if( !VR_Check( xrCreateSession( vr.instance, &info, &vr.session ), "xrCreateSession" ) ) {
		vr.session = XR_NULL_HANDLE;
		return false;
	}

	XrReferenceSpaceCreateInfo space = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
	space.poseInReferenceSpace.orientation.w = 1;
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
	VR_Check( xrCreateReferenceSpace( vr.session, &space, &vr.localSpace ), "espace LOCAL" );
	space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
	VR_Check( xrCreateReferenceSpace( vr.session, &space, &vr.viewSpace ), "espace VIEW" );
	VR_CreateAppSpace();

	if( !VR_Check( xrEnumerateViewConfigurationViews( vr.instance, vr.system,
			XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &count, conf ), "vues" ) || count != 2 ) {
		VR_DestroySession();
		return false;
	}
	vr.recWidth = conf[0].recommendedImageRectWidth;
	vr.recHeight = conf[0].recommendedImageRectHeight;
	vr.maxWidth = conf[0].maxImageRectWidth;
	vr.maxHeight = conf[0].maxImageRectHeight;

	count = 0;
	if( !VR_Check( xrEnumerateSwapchainFormats( vr.session, 256, &count, formats ), "formats" ) )
		count = 0;
	vr.colorFormat = count ? formats[0] : GL_RGBA8_VR;
	for( i = 0; i < count; i++ )
		if( formats[i] == GL_RGBA8_VR )
			vr.colorFormat = GL_RGBA8_VR;
#ifdef __ANDROID__
	/* le moteur écrit déjà en gamma : le compositeur doit lire les textures en sRGB.
	   Hôte Mac : ANGLE Metal ne sait pas couper l'encodage sRGB, on reste en RGBA8 (unorm_is_linear false). */
	for( i = 0; i < count; i++ )
		if( formats[i] == GL_SRGB8_ALPHA8_VR )
			vr.colorFormat = GL_SRGB8_ALPHA8_VR;
#endif

	VRLOG( "%u formats de swapchain, choisi 0x%llX", count, (unsigned long long)vr.colorFormat );

	if( !VR_InputAttach( vr.instance, vr.session ) )
		VRERR( "manettes non attachées" );
	VRLOG( "session créée, oeil recommandé %dx%d", vr.recWidth, vr.recHeight );
	return true;
}

static void VR_RequestRefresh( void )
{
	PFN_xrEnumerateDisplayRefreshRatesFB enumerate = NULL;
	PFN_xrRequestDisplayRefreshRateFB request = NULL;
	float rates[16], best = 0, wanted;
	uint32_t count = 0, i;

	if( !vr.hasRefreshExt || !vr_refresh )
		return;
	vr_refresh->modified = false;
	wanted = vr_refresh->value;
	xrGetInstanceProcAddr( vr.instance, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction *)&enumerate );
	xrGetInstanceProcAddr( vr.instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction *)&request );
	if( !enumerate || !request || !VR_Check( enumerate( vr.session, 16, &count, rates ), "fréquences" ) )
		return;
	for( i = 0; i < count; i++ )
		if( !best || fabsf( rates[i] - wanted ) < fabsf( best - wanted ) )
			best = rates[i];
	if( best && VR_Check( request( vr.session, best ), "xrRequestDisplayRefreshRateFB" ) )
		VRLOG( "fréquence demandée : %.0f Hz", best );
}

static void VR_SessionBegun( void )
{
	if( vr.hasPerfExt ) {
		PFN_xrPerfSettingsSetPerformanceLevelEXT set = NULL;
		xrGetInstanceProcAddr( vr.instance, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction *)&set );
		if( set ) {
			set( vr.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT );
			set( vr.session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT );
		}
	}
#ifdef __ANDROID__
	if( vr.hasThreadExt ) {
		PFN_xrSetAndroidApplicationThreadKHR set = NULL;
		xrGetInstanceProcAddr( vr.instance, "xrSetAndroidApplicationThreadKHR", (PFN_xrVoidFunction *)&set );
		if( set )
			set( vr.session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, (uint32_t)syscall( SYS_gettid ) );
	}
#endif
	VR_RequestRefresh();
}

static void VR_StateChanged( XrSessionState state )
{
	vr.state = state;
	vr.focused = ( state == XR_SESSION_STATE_FOCUSED );
	VRLOG( "état de session : %d", (int)state );

	switch( state ) {
	case XR_SESSION_STATE_READY: {
		XrSessionBeginInfo begin = { XR_TYPE_SESSION_BEGIN_INFO };
		begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
		if( VR_Check( xrBeginSession( vr.session, &begin ), "xrBeginSession" ) ) {
			vr.running = true;
			VR_SessionBegun();
		}
		break;
	}
	case XR_SESSION_STATE_STOPPING:
		if( vr.frameOpen ) {
			XrFrameEndInfo end = { XR_TYPE_FRAME_END_INFO };
			VR_ReleaseImages();
			end.displayTime = vr.displayTime;
			end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
			xrEndFrame( vr.session, &end );
			vr.frameOpen = false;
		}
		vr.running = false;
		VR_InputClear();
		VR_Check( xrEndSession( vr.session ), "xrEndSession" );
		break;
	case XR_SESSION_STATE_EXITING:
		vr.exiting = true;
		VR_DestroySession();
		Cbuf_ExecuteText( EXEC_APPEND, "quit\n" );
		break;
	case XR_SESSION_STATE_LOSS_PENDING:
		VR_DestroySession();
		break;
	default:
		break;
	}
}

void VR_PollEvents( void )
{
	XrEventDataBuffer event;

	if( vr.instance == XR_NULL_HANDLE )
		return;
	for( ;; ) {
		event.type = XR_TYPE_EVENT_DATA_BUFFER;
		event.next = NULL;
		if( xrPollEvent( vr.instance, &event ) != XR_SUCCESS )
			break;
		switch( event.type ) {
		case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: {
			const XrEventDataSessionStateChanged *e = (const XrEventDataSessionStateChanged *)&event;
			if( e->session == vr.session && vr.session != XR_NULL_HANDLE )
				VR_StateChanged( e->state );
			break;
		}
		case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING: {
			const XrEventDataReferenceSpaceChangePending *e = (const XrEventDataReferenceSpaceChangePending *)&event;
			if( e->session == vr.session && e->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL )
				vr.systemRecenterTime = e->changeTime;
			break;
		}
		case XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB: {
			const XrEventDataDisplayRefreshRateChangedFB *e = (const XrEventDataDisplayRefreshRateChangedFB *)&event;
			Com_Printf( "vr : fréquence %.0f -> %.0f Hz\n", e->fromDisplayRefreshRate, e->toDisplayRefreshRate );
			break;
		}
		case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
			Cbuf_ExecuteText( EXEC_APPEND, "quit\n" );
			break;
		default:
			break;
		}
	}
}

bool VR_SessionRunning( void )
{
	return vr.running;
}

void VR_Recenter( void )
{
	vr.wantRecenter = true;
}

/* place l'origine du jeu sur la tête, face au regard (lacet seul) */
static void VR_ApplyRecenter( void )
{
	XrSpaceLocation loc = { XR_TYPE_SPACE_LOCATION };
	const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
	float yaw;

	if( vr.systemRecenterTime && vr.displayTime >= vr.systemRecenterTime ) {
		/* recentrage système : LOCAL a déjà bougé, notre décalage devient faux */
		vr.systemRecenterTime = 0;
		memset( &vr.spaceOffset, 0, sizeof( vr.spaceOffset ) );
		vr.spaceOffset.orientation.w = 1;
		VR_CreateAppSpace();
	}

	if( !vr.wantRecenter )
		return;
	if( !VR_Check( xrLocateSpace( vr.viewSpace, vr.localSpace, vr.displayTime, &loc ), "recentrage" )
			|| ( loc.locationFlags & need ) != need )
		return;
	vr.wantRecenter = false;
	yaw = VR_Yaw( loc.pose.orientation );
	vr.spaceOffset.orientation.x = 0;
	vr.spaceOffset.orientation.y = sinf( yaw * 0.5f );
	vr.spaceOffset.orientation.z = 0;
	vr.spaceOffset.orientation.w = cosf( yaw * 0.5f );
	vr.spaceOffset.position = loc.pose.position;
	VR_CreateAppSpace();
}

/* ------------------------------------------------------------------ écran 2D */

static void VR_UpdateHud( float dt )
{
	bool menu = ( cls.key_dest == key_menu );
	float headYaw, diff, start, k;
	XrVector3f p;

	if( !vr.headValid )
		return;
	headYaw = VR_Yaw( vr.head.orientation );
	p = vr.head.position;

	if( !vr.hudPlaced || ( menu && !vr.hudWasMenu ) ) {
		vr.hudYaw = headYaw;
		vr.hudAnchor = p;
		vr.hudPlaced = true;
		vr.hudFollowing = false;
	}
	vr.hudWasMenu = menu;

	/* menu : fixe (on vise dessus), sauf si on lui tourne le dos ; en jeu : suit la tête en douceur */
	diff = remainderf( headYaw - vr.hudYaw, 2 * VR_PI );
	start = ( menu ? 70.0f : 25.0f ) * VR_PI / 180.0f;
	if( fabsf( diff ) > start )
		vr.hudFollowing = true;
	else if( fabsf( diff ) < 3.0f * VR_PI / 180.0f )
		vr.hudFollowing = false;
	if( vr.hudFollowing ) {
		k = dt * 6.0f;
		vr.hudYaw += diff * ( k < 1 ? k : 1 );
		if( menu )
			vr.hudAnchor = p;
	}
	if( !menu ) {
		k = dt * 8.0f;
		if( k > 1 )
			k = 1;
		vr.hudAnchor.x += ( p.x - vr.hudAnchor.x ) * k;
		vr.hudAnchor.y += ( p.y - vr.hudAnchor.y ) * k;
		vr.hudAnchor.z += ( p.z - vr.hudAnchor.z ) * k;
	}
}

static void VR_HudQuad( XrPosef *pose, XrExtent2Df *size )
{
	float dist = vr_huddist && vr_huddist->value > 0.3f ? vr_huddist->value : 2.0f;
	float width = vr_hudwidth && vr_hudwidth->value > 0.3f ? vr_hudwidth->value : 2.4f;
	const vr_swapchain_t *sc = &vr.sc[SC_HUD];

	pose->orientation.x = 0;
	pose->orientation.y = sinf( vr.hudYaw * 0.5f );
	pose->orientation.z = 0;
	pose->orientation.w = cosf( vr.hudYaw * 0.5f );
	pose->position.x = vr.hudAnchor.x - sinf( vr.hudYaw ) * dist;
	pose->position.y = vr.hudAnchor.y;
	pose->position.z = vr.hudAnchor.z - cosf( vr.hudYaw ) * dist;
	size->width = width;
	size->height = sc->width ? width * sc->height / sc->width : width * 9.0f / 16.0f;
}

bool VR_HudRay( const XrPosef *aim, float *u, float *v )
{
	XrPosef quad;
	XrExtent2Df size;
	XrVector3f d;
	float c, s, dx, dy, dz, px, pz, lx, lz, t;

	if( !vr.haveHud || !vr.hudPlaced )
		return false;
	VR_HudQuad( &quad, &size );
	d = VR_Rotate( aim->orientation, 0, 0, -1 );
	/* passage dans le repère du quad (il fait face à +z local) */
	c = cosf( vr.hudYaw );
	s = sinf( vr.hudYaw );
	dx = aim->position.x - quad.position.x;
	dy = aim->position.y - quad.position.y;
	dz = aim->position.z - quad.position.z;
	px = dx * c - dz * s;
	pz = dx * s + dz * c;
	lx = d.x * c - d.z * s;
	lz = d.x * s + d.z * c;
	if( lz > -0.001f )
		return false;
	t = -pz / lz;
	if( t <= 0 )
		return false;
	*u = 0.5f + ( px + t * lx ) / size.width;
	*v = 0.5f - ( dy + t * d.y ) / size.height;
	return *u >= 0 && *u <= 1 && *v >= 0 && *v <= 1;
}

/* ------------------------------------------------------------------ image */

/* ------------------------------------------------------------------ mesures (vr_trace 1) */

static struct {
	XrTime prev;
	XrDuration period;
	uint64_t start, since, work, workMax;
	int frames, missed;
} vrStat;

static void VR_StatBegin( const XrFrameState *state )
{
	if( vrStat.prev && state->predictedDisplayPeriod > 0 ) {
		const int n = (int)( ( state->predictedDisplayTime - vrStat.prev ) / (double)state->predictedDisplayPeriod + 0.5 );
		if( n > 1 )
			vrStat.missed += n - 1;
	}
	vrStat.prev = state->predictedDisplayTime;
	vrStat.period = state->predictedDisplayPeriod;
	vrStat.start = Sys_Microseconds();
}

/* toutes les 10 s : cadence tenue, images manquées, temps de travail par image */
static void VR_StatEnd( void )
{
	const uint64_t now = Sys_Microseconds(), work = now - vrStat.start;

	vrStat.work += work;
	if( work > vrStat.workMax )
		vrStat.workMax = work;
	vrStat.frames++;
	if( !vrStat.since )
		vrStat.since = now;
	if( now - vrStat.since < 10000000 )
		return;
	if( vr_trace && vr_trace->integer )
		Com_Printf( "vrstat %.1f images/s sur %.0f Hz, %d manquees, travail %.1f ms (max %.1f), oeil %dx%d\n",
			vrStat.frames * 1e6 / ( now - vrStat.since ), vrStat.period ? 1e9 / vrStat.period : 0.0, vrStat.missed,
			vrStat.work / 1000.0 / vrStat.frames, vrStat.workMax / 1000.0, vr.sc[SC_LEFT].width, vr.sc[SC_LEFT].height );
	vrStat.since = now;
	vrStat.frames = vrStat.missed = 0;
	vrStat.work = vrStat.workMax = 0;
}

void VR_BeginFrame( void )
{
	XrFrameWaitInfo wait = { XR_TYPE_FRAME_WAIT_INFO };
	XrFrameState state = { XR_TYPE_FRAME_STATE };
	XrFrameBeginInfo begin = { XR_TYPE_FRAME_BEGIN_INFO };
	XrViewLocateInfo locate = { XR_TYPE_VIEW_LOCATE_INFO };
	XrViewState viewState = { XR_TYPE_VIEW_STATE };
	XrSpaceLocation head = { XR_TYPE_SPACE_LOCATION };
	XrView views[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
	uint32_t count = 0;
	float dt;

	if( vr.instance == XR_NULL_HANDLE || vr.frameOpen )
		return;
	VR_PollEvents();

	if( vr.session == XR_NULL_HANDLE ) {
		if( vr.exiting )
			return;
		/* ref_gl doit être chargé et son contexte courant */
		if( !VID_RefreshIsActive() || Sys_Milliseconds() < vr.retryTime )
			return;
		if( !VR_CreateSession() ) {
			vr.retryTime = Sys_Milliseconds() + 1000;
			return;
		}
		VR_PollEvents();
	}
	if( !vr.running ) {
		vrStat.prev = 0;
		Sys_Sleep( 10 ); /* casque posé : ne pas tourner à vide */
		return;
	}

	XrResult waited = xrWaitFrame( vr.session, &wait, &state );
	if( !VR_Check( waited, "xrWaitFrame" ) ) {
		if( waited == XR_ERROR_SESSION_LOST )
			VR_DestroySession(); /* recréée à l'image suivante */
		return;
	}
	if( !VR_Check( xrBeginFrame( vr.session, &begin ), "xrBeginFrame" ) )
		return;
	vr.frameOpen = true;
	vr.shouldRender = state.shouldRender;
	vr.displayTime = state.predictedDisplayTime;
	dt = vr.lastDisplayTime ? ( vr.displayTime - vr.lastDisplayTime ) * 1e-9f : 0;
	if( dt < 0 || dt > 0.1f )
		dt = 0.1f;
	vr.lastDisplayTime = vr.displayTime;

	if( vr_refresh && vr_refresh->modified )
		VR_RequestRefresh();

	VR_ApplyRecenter();

	VR_StatBegin( &state );

	/* pose perdue : on garde la dernière valide, sinon le monde clignote */
	if( XR_SUCCEEDED( xrLocateSpace( vr.viewSpace, vr.appSpace, vr.displayTime, &head ) )
			&& ( head.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT ) ) {
		vr.head.orientation = head.pose.orientation;
		if( head.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT )
			vr.head.position = head.pose.position;
		vr.headValid = true;
	}

	/* en menu, tête partie à plus de 40 cm de l'origine (casque enfilé après le lancement, joueur qui se
	   lève) : recentrer, sinon le menu et la hauteur des yeux restent ceux de la table */
	if( vr.headValid && vr.focused && cls.key_dest == key_menu ) {
		const XrVector3f *p = &vr.head.position;
		if( p->x * p->x + p->y * p->y + p->z * p->z > 0.4f * 0.4f )
			vr.wantRecenter = true;
	}

	locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
	locate.displayTime = vr.displayTime;
	locate.space = vr.appSpace;
	if( XR_SUCCEEDED( xrLocateViews( vr.session, &locate, &viewState, 2, &count, views ) ) && count == 2
			&& ( viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT ) ) {
		vr.views[0] = views[0];
		vr.views[1] = views[1];
		vr.viewsValid = true;
	}

	VR_InputSync( vr.session, vr.appSpace, vr.displayTime );

	/* premier recentrage quand le suivi est stable : la hauteur des yeux devient l'origine */
	if( !vr.firstRecenterDone && vr.focused && vr.headValid && ++vr.focusedFrames > 30 ) {
		vr.firstRecenterDone = true;
		vr.wantRecenter = true;
	}

	VR_UpdateHud( dt );
}

/* xrEndFrame avec les dernières images disponibles */
static void VR_SubmitFrame( void )
{
	XrCompositionLayerProjection proj = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
	XrCompositionLayerQuad quad = { XR_TYPE_COMPOSITION_LAYER_QUAD };
	XrFrameEndInfo end = { XR_TYPE_FRAME_END_INFO };
	const XrCompositionLayerBaseHeader *layers[2];
	uint32_t n = 0;

	if( !vr.frameOpen )
		return;

	if( vr.shouldRender && vr.haveProj ) {
		proj.space = vr.appSpace;
		proj.viewCount = 2;
		proj.views = vr.projViews;
		layers[n++] = (const XrCompositionLayerBaseHeader *)&proj;
	}
	if( vr.shouldRender && vr.haveHud && vr.hudPlaced ) {
		/* sans monde derrière (menu principal, chargement) l'écran est opaque ; alpha prémultiplié sinon */
		quad.layerFlags = vr.haveProj ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT : 0;
		quad.space = vr.appSpace;
		quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
		quad.subImage.swapchain = vr.sc[SC_HUD].handle;
		quad.subImage.imageRect.extent.width = vr.sc[SC_HUD].width;
		quad.subImage.imageRect.extent.height = vr.sc[SC_HUD].height;
		VR_HudQuad( &quad.pose, &quad.size );
		layers[n++] = (const XrCompositionLayerBaseHeader *)&quad;
	}

	end.displayTime = vr.displayTime;
	end.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
	end.layerCount = n;
	end.layers = layers;
	VR_Check( xrEndFrame( vr.session, &end ), "xrEndFrame" );
	VR_StatEnd();
	vr.frameOpen = false;
}

void VR_EndFrame( void )
{
	vr.renderDepth = 0;
	/* ERR_DROP au milieu d'un rendu : rendre les images */
	if( vr.sc[SC_LEFT].acquired || vr.sc[SC_RIGHT].acquired || vr.sc[SC_HUD].acquired ) {
		RF_VR_SetTargets( NULL );
		VR_ReleaseImages();
	}
	VR_SubmitFrame();
}

static bool VR_PrepareTargets( vr_targets_t *t )
{
	float scale = vr_resscale->value;
	int w, h, i;

	if( scale < 0.5f )
		scale = 0.5f;
	if( scale > 2.0f )
		scale = 2.0f;
	w = (int)( vr.recWidth * scale ) & ~1;
	h = (int)( vr.recHeight * scale ) & ~1;
	if( vr.maxWidth && w > vr.maxWidth )
		w = vr.maxWidth;
	if( vr.maxHeight && h > vr.maxHeight )
		h = vr.maxHeight;

	if( !viddef.width || !viddef.height )
		return false;
	for( i = 0; i < 2; i++ )
		if( !VR_EnsureSwapchain( i, w, h ) )
			return false;
	if( !VR_EnsureSwapchain( SC_HUD, viddef.width, viddef.height ) )
		return false;

	memset( t, 0, sizeof( *t ) );
	t->width = w;
	t->height = h;
	t->hudWidth = viddef.width;
	t->hudHeight = viddef.height;
	t->msaaSamples = vr_msaa->integer > 1 ? 4 : 1;
	for( i = 0; i < 2; i++ )
		if( !VR_AcquireImage( &vr.sc[i], &t->eyeColorTex[i] ) )
			return false;
	return VR_AcquireImage( &vr.sc[SC_HUD], &t->hudColorTex );
}

void VR_RenderBegin( void )
{
	vr_targets_t targets;

	if( vr.renderDepth++ > 0 )
		return;
	VR_BeginFrame(); /* sans effet si android_main l'a déjà ouverte */

	if( vr.frameOpen && vr.shouldRender ) {
		if( VR_PrepareTargets( &targets ) ) {
			RF_VR_SetTargets( &targets );
			return;
		}
		VR_ReleaseImages();
	}
	RF_VR_SetTargets( NULL );
}

void VR_RenderEnd( void )
{
	int i;

	if( vr.renderDepth <= 0 || --vr.renderDepth > 0 )
		return;

	if( vr.frameOpen && vr.sc[SC_HUD].acquired ) {
		vr.haveProj = RF_VR_WorldRendered() && vr.viewsValid;
		vr.haveHud = true;
		for( i = 0; i < 2; i++ ) {
			XrCompositionLayerProjectionView *pv = &vr.projViews[i];
			memset( pv, 0, sizeof( *pv ) );
			pv->type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
			pv->pose = vr.views[i].pose;
			pv->fov = vr.views[i].fov;
			pv->subImage.swapchain = vr.sc[i].handle;
			pv->subImage.imageRect.extent.width = vr.sc[i].width;
			pv->subImage.imageRect.extent.height = vr.sc[i].height;
		}
		RF_VR_SetTargets( NULL );
		VR_ReleaseImages();
	}
	VR_SubmitFrame();
}

void VR_BeforeVideoShutdown( void )
{
	/* la session est liée au contexte EGL de ref_gl ; elle sera recréée à la prochaine image */
	if( vr.session != XR_NULL_HANDLE ) {
		RF_VR_SetTargets( NULL );
		VR_DestroySession();
		VR_InputClear();
	}
	vr.renderDepth = 0;
	vr.retryTime = 0;
}

void VR_Shutdown( void )
{
	VR_DestroySession();
	VR_InputShutdown();
	if( vr.instance != XR_NULL_HANDLE )
		xrDestroyInstance( vr.instance );
	vr.instance = XR_NULL_HANDLE;
	vr.system = XR_NULL_SYSTEM_ID;
}

/* ------------------------------------------------------------------ poses pour le jeu */

/* OpenXR (x droite, y haut, z arrière, mètres) -> moteur (x avant, y gauche, z haut, unités) */
static void VR_ConvertPose( const XrPosef *in, float scale, vr_pose_t *out )
{
	static const float dirs[3][3] = { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } };
	float *a = out->axis;
	float pitch, fz;
	int i;

	out->origin[0] = -in->position.z * scale;
	out->origin[1] = -in->position.x * scale;
	out->origin[2] = in->position.y * scale;

	for( i = 0; i < 3; i++ ) {
		XrVector3f v = VR_Rotate( in->orientation, dirs[i][0], dirs[i][1], dirs[i][2] );
		a[i * 3 + 0] = -v.z;
		a[i * 3 + 1] = -v.x;
		a[i * 3 + 2] = v.y;
	}

	fz = a[2] > 1 ? 1 : ( a[2] < -1 ? -1 : a[2] );
	pitch = -asinf( fz );
	out->angles[PITCH] = RAD2DEG( pitch );
	if( fabsf( fz ) < 0.9999f ) {
		out->angles[YAW] = RAD2DEG( atan2f( a[1], a[0] ) );
		out->angles[ROLL] = RAD2DEG( atan2f( a[5], a[8] ) );
	} else {
		out->angles[YAW] = RAD2DEG( atan2f( -a[3], a[4] ) );
		out->angles[ROLL] = 0;
	}
}

void VR_GetState( vr_state_t *out )
{
	XrPosef aim, grip, left;
	bool aimValid, gripValid, leftValid;
	float scale = vr_worldscale && vr_worldscale->value > 1 ? vr_worldscale->value : 32.0f;
	int i;

	memset( out, 0, sizeof( *out ) );
	out->worldScale = scale;
	out->turnYaw = cl.viewangles[YAW];
	out->active = vr.running && vr.headValid && vr.viewsValid;
	if( !out->active )
		return;

	VR_ConvertPose( &vr.head, scale, &out->head );
	for( i = 0; i < 2; i++ ) {
		const XrFovf *fov = &vr.views[i].fov;
		VR_ConvertPose( &vr.views[i].pose, scale, &out->eye[i].pose );
		out->eye[i].tan[0] = tanf( fov->angleLeft );
		out->eye[i].tan[1] = tanf( fov->angleRight );
		out->eye[i].tan[2] = tanf( fov->angleUp );
		out->eye[i].tan[3] = tanf( fov->angleDown );
	}

	VR_InputPoses( &aim, &aimValid, &grip, &gripValid, &left, &leftValid );
	out->aimValid = aimValid;
	out->gripValid = gripValid;
	out->leftValid = leftValid;
	VR_ConvertPose( &aim, scale, &out->aim );
	VR_ConvertPose( &grip, scale, &out->grip );
	VR_ConvertPose( &left, scale, &out->left );
}

#endif // WF_VR
