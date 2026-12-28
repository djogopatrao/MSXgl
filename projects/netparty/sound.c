// The timer interrupt: counts the frames and plays the music. All of this module, the player and the song are at 8000h or above
#include "msxgl.h"
#include "arkos/akm_player.h"

extern const u8 g_Song[];
extern bool g_Is50Hz;

volatile u8 g_Frame;
volatile u16 g_MusicFrames;							// Seen by tools/nettest
static u8 s_Skip;

//-----------------------------------------------------------------------------
void Sound_Start()
{
	AKM_Play(0, g_Song);
}

//-----------------------------------------------------------------------------
void Sound_Update()
{
	g_Frame++;
	if (!g_Is50Hz && ++s_Skip == 6)					// The song is for 50 Hz
	{
		s_Skip = 0;
		return;
	}
	AKM_Update();
	g_MusicFrames++;
}
