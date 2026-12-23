#include "audio/music_mix.h"

#include "audio/mixer.h"

#include <SDL3_mixer/SDL_mixer.h>

MUSIC_MIX::MUSIC_MIX(const STRING& p_name, MIX_Audio* p_audio)
	: MUSIC(p_name), m_audio(p_audio), m_track(nullptr), m_volume(0)
{
}

MUSIC_MIX::~MUSIC_MIX()
{
	if (m_track) {
		MIX_StopTrack(m_track, 0);
#ifndef __SWITCH__
		MIX_DestroyTrack(m_track);
#endif
		m_track = nullptr;
	}
	if (m_audio) {
#ifndef __SWITCH__
		MIX_DestroyAudio(m_audio);
#endif
		m_audio = nullptr;
	}
}

int MUSIC_MIX::IsPlaying()
{
	return m_track && MIX_TrackPlaying(m_track) ? 1 : 0;
}

void MUSIC_MIX::Tact()
{
}

void MUSIC_MIX::Pause()
{
	if (m_track)
		MIX_PauseTrack(m_track);
}

void MUSIC_MIX::Resume()
{
	if (m_track)
		MIX_ResumeTrack(m_track);
}

void MUSIC_MIX::Stop()
{
	if (m_track)
		MIX_StopTrack(m_track, 0);
}

void MUSIC_MIX::Play()
{
	if (!m_audio)
		return;
	if (!m_track) {
#ifdef __SWITCH__
		m_track = MixerMusicTrack();
#else
		m_track = MIX_CreateTrack(MixerMixer());
#endif
	}
	if (!m_track)
		return;
	MIX_SetTrackAudio(m_track, m_audio);
	MIX_SetTrackGain(m_track, Mixer_Gain(m_volume));
	SDL_PropertiesID props = SDL_CreateProperties();
	if (props) {
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
		MIX_PlayTrack(m_track, props);
		SDL_DestroyProperties(props);
	}
	else {
		MIX_SetTrackLoops(m_track, -1);
		MIX_PlayTrack(m_track, 0);
	}
}

void MUSIC_MIX::SetVolume(int p_volume)
{
	m_volume = p_volume;
	if (m_track)
		MIX_SetTrackGain(m_track, Mixer_Gain(m_volume));
}

void MUSIC_MIX::Mix(float* p_out, int p_frames)
{
	(void) p_out;
	(void) p_frames;
}
