/*
 * What src/client/menu/menu.c and videomenu.c link against and
 * tests/menu/menukey_test.c does not look at: each function does nothing
 * and gives 0, each variable is a NULL pointer. A file of its own, with no
 * header, so that no type has to be repeated. A name missing here is a link
 * error of the test.
 */

#define F(name) long name(void); long name(void) { return 0; }
#define V(name) extern long name; long name;
/* counted, as what a turn of the screen must not do (FIX207) */
extern int effects;
#define E(name) long name(void); long name(void) { effects++; return 0; }

F(CalcFov) F(Cbuf_Execute) F(CL_Disconnect) E(CL_PingServers_f) F(CL_Quit_f)
F(CL_UpscaleMetalFXAvailable) F(CL_UpscaleVTAvailable)
F(CL_UpscaleVTFacts) F(CL_UpscaleVTFetchStart)
F(CL_UpscaleVTItem) F(CL_UpscaleVTState) F(COM_Parse)
F(Com_Printf) F(COM_StripExtension2) F(Con_ClearNotify)
F(Cmd_ExecutingLine) F(Cmd_TextIsPlain)
E(Cvar_ForceSet) F(Cvar_FindVar) F(Cvar_ServerReplaced)
F(Draw_FadeScreen) F(Draw_Fill)
F(Draw_FindPic)
F(FS_FreeFile) E(FS_LoadFile2)
F(IN_ApplyJoyPreset) F(IN_GetClipboardText) F(IN_MatchJoyPreset)
F(IN_NumpadIsOn) F(IN_SetClipboardText) F(IsCalibrationZero)
F(Cbuf_AddLine) F(Key_ClearTyping)
F(NET_Config) F(OGG_Init)
F(OGG_InitTrackList) F(OGG_PlayTrack) F(OGG_Shutdown) F(OGG_Status) F(OGG_Stop)
F(Optimize_Choose) F(Optimize_FromMenu) F(Optimize_Init) F(Optimize_Result)
F(Optimize_SetShow) F(Optimize_EndsGame) F(Optimize_SpeedFromMenu) F(Optimize_SpeedRefusal) E(Optimize_SpeedWhy) F(Optimize_SetSpeedShow) F(Q_sort_stricmp) F(Q_strchrs) F(Q_strdel)
F(Q_strins) F(Q_strisnum) F(Q_strlcat) F(Q_strrchrs) F(Q_strupr) F(R_EndFrame)
F(R_RegisterModel) F(R_RegisterSkin) F(R_RenderFrame)
F(RTPreset_Init) F(RTPreset_SaveSet) E(S_StartLocalSound) F(SCR_DirtyScreen)
F(S_StopAllSounds) F(SCR_StopCinematic) F(R_SetPalette)
F(StartCalibration) F(StrList_Append) F(StrList_Compress) F(StrList_Expand)
F(StrList_Find) F(StrList_Free) F(SV_Shutdown)
F(VID_HasRenderer)

V(gyro_mode) V(joy_layout) V(joy_pitchspeed)
V(name) V(show_gyro) V(show_haptic) V(skin)
