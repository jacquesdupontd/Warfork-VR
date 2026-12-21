/*
 * Warfork VR - rendu stéréo vers les swapchains OpenXR (Android uniquement).
 */
#ifndef R_VR_H
#define R_VR_H

#ifdef __ANDROID__

void R_VR_BeginFrame( void );           // début d'image : pose la cible HUD et l'efface en transparent
void R_VR_EndFrame( void );             // fin d'image : rend la main à la surface factice
void R_VR_Shutdown( void );
bool R_VR_Active( void );               // l'image en cours a des cibles VR
bool R_VR_IsHudTarget( void );          // le framebuffer 0 est la couche HUD (écriture alpha)
void R_VR_EyeSize( int *width, int *height );
void R_VR_BindEye( int eye );           // cible de l'oeil, effacée
void R_VR_EndEye( void );
void R_VR_BindHud( void );
void R_VR_MarkWorldRendered( void );

#else

#define R_VR_Active() false

#endif

#endif // R_VR_H
