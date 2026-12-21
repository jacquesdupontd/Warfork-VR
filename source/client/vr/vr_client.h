/*
 * Warfork VR - interface du module OpenXR du client (source/client/vr/), Quest et hôte de test Mac.
 */
#ifndef WF_VR_CLIENT_H
#define WF_VR_CLIENT_H

#include <stdbool.h>
#include "../../vr/vr_shared.h"

/* Appelées par android_sys.c (android_main) ou host/host_sys.c (main). Init avant Qcommon_Init : loader, instance, système. */
#ifdef __ANDROID__
struct android_app;
void VR_Android_Init( struct android_app *app );
#else
void VR_Host_Init( void );
#endif
void VR_Shutdown( void );
void VR_PollEvents( void );                       /* événements OpenXR (états de session, recentrage) */
bool VR_SessionRunning( void );
void VR_BeginFrame( void );                       /* crée la session quand ref_gl est prêt ; xrWaitFrame, xrBeginFrame, actions, poses */
void VR_EndFrame( void );                         /* termine la trame si SCR_UpdateScreen ne l'a pas fait */

/* Appelées par le client. */
void VR_RenderBegin( void );                      /* SCR_UpdateScreen, avant RF_BeginFrame */
void VR_RenderEnd( void );                        /* SCR_UpdateScreen, après RF_EndFrame */
void VR_BeforeVideoShutdown( void );              /* avant la destruction du contexte GL */

/* Appelées par android_input.c. */
void VR_Commands( void );                         /* IN_Commands : boutons -> Key_Event, curseur des menus */
void VR_ApplyTurn( float *viewangles, float frametime );  /* IN_MouseMove : rotation au stick droit */
bool VR_GetThumbsticks( float sticks[4] );        /* stick gauche [0]=x [1]=y (bas positif) ; [2],[3]=0 */

/* Appelée par VID_GetPixelRatio. */
float VR_UiScale( void );

/* Pour le cgame (trap). */
void VR_GetState( vr_state_t *out );

#endif
