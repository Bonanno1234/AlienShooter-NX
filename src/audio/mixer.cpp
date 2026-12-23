#include "audio/mixer.h"

#include "audio/music.h"
#include "audio/sfxbuffer.h"
#include "audio/sound.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <math.h>
#include <map>
#include <string>
#include "platform/paths.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef __SWITCH__
#define OV_EXCLUDE_STATIC_CALLBACKS
#include "audio/minivorbis.h"
#endif

static SDL_AudioStream* s_stream;
static int s_paused;
static MIX_Mixer* s_mix = nullptr;
static std::map<SOUND_SAMPLE*, MIX_Audio*> s_sampleAudio;
static std::map<std::string, std::pair<void*, size_t>> s_musicFileCache;
#ifdef __SWITCH__
static std::map<std::string, MIX_Audio*> s_musicAudioCache;
static std::vector<MIX_Audio*> s_retiredMusicAudio;
static MIX_Track* s_switchMusicTrack = nullptr;
static SDL_Mutex* s_musicCacheMutex = nullptr;
static SDL_Thread* s_musicPreloadThread = nullptr;
static volatile bool s_musicPreloadStop = false;

static std::string NormalizeMusicCacheKey(const std::string& p_path)
{
	std::string out = p_path;
	for (char& c : out) {
		if (c == '\\') c = '/';
		else if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
	}
	return out;
}

struct MemOggStream {
	const unsigned char* data;
	size_t size;
	size_t pos;
};

static size_t MemOggRead(void* ptr, size_t size, size_t nmemb, void* datasource)
{
	MemOggStream* s = static_cast<MemOggStream*>(datasource);
	if (!s || size == 0 || nmemb == 0 || s->pos >= s->size) return 0;
	size_t avail = (s->size - s->pos) / size;
	size_t toRead = nmemb < avail ? nmemb : avail;
	if (toRead > 0) {
		std::memcpy(ptr, s->data + s->pos, toRead * size);
		s->pos += toRead * size;
	}
	return toRead;
}

static int MemOggSeek(void* datasource, ogg_int64_t offset, int whence)
{
	MemOggStream* s = static_cast<MemOggStream*>(datasource);
	if (!s) return -1;
	ogg_int64_t next = 0;
	if (whence == SEEK_SET) next = offset;
	else if (whence == SEEK_CUR) next = (ogg_int64_t) s->pos + offset;
	else if (whence == SEEK_END) next = (ogg_int64_t) s->size + offset;
	else return -1;
	if (next < 0 || (size_t) next > s->size) return -1;
	s->pos = (size_t) next;
	return 0;
}

static long MemOggTell(void* datasource)
{
	MemOggStream* s = static_cast<MemOggStream*>(datasource);
	return s ? (long) s->pos : -1;
}

static MIX_Audio* DecodeOggBufferToRawAudio(const void* p_data, size_t p_size)
{
	if (!s_mix || !p_data || p_size == 0) return nullptr;
	MemOggStream mem{static_cast<const unsigned char*>(p_data), p_size, 0};
	ov_callbacks cb{MemOggRead, MemOggSeek, nullptr, MemOggTell};
	OggVorbis_File vf;
	if (ov_open_callbacks(&mem, &vf, nullptr, 0, cb) < 0) {
		return nullptr;
	}
	vorbis_info* info = ov_info(&vf, -1);
	ogg_int64_t totalFrames = ov_pcm_total(&vf, -1);
	MIX_Audio* audio = nullptr;
	if (info && info->channels > 0 && info->rate > 0 && totalFrames > 0) {
		const size_t frameBytes = (size_t) info->channels * sizeof(short);
		const size_t totalBytes = (size_t) totalFrames * frameBytes;
		char* pcm = static_cast<char*>(SDL_malloc(totalBytes));
		if (pcm) {
			size_t doneBytes = 0;
			while (doneBytes < totalBytes && !s_musicPreloadStop) {
				int bitstream = 0;
				size_t remain = totalBytes - doneBytes;
				int want = remain > 65536 ? 65536 : (int) remain;
				long got = ov_read(&vf, pcm + doneBytes, want, 0, 2, 1, &bitstream);
				if (got <= 0) break;
				doneBytes += (size_t) got;
			}
			if (doneBytes > 0 && !s_musicPreloadStop) {
				SDL_AudioSpec spec{SDL_AUDIO_S16, info->channels, (int) info->rate};
				audio = MIX_LoadRawAudioNoCopy(s_mix, pcm, doneBytes, &spec, true);
				if (!audio) {
					SDL_free(pcm);
				}
			}
			else {
				SDL_free(pcm);
			}
		}
	}
	ov_clear(&vf);
	return audio;
}

static int SDLCALL PreloadSwitchMusicThread(void*)
{
	static const char* kTracks[] = {
		"Music/menu_mus.ogg",
		"Music/mus00.ogg",
		"Music/mus01.ogg",
		"Music/mus02.ogg",
		"Music/mus03.ogg",
		"Music/wind.ogg",
		"Music/end.ogg"
	};
	const std::string base = Platform_BasePath();
	for (const char* rel : kTracks) {
		if (s_musicPreloadStop || !s_mix) {
			break;
		}
		const std::string fullPath = base + rel;
		const std::string key = NormalizeMusicCacheKey(fullPath);
		size_t fileSize = 0;
		void* fileData = SDL_LoadFile(fullPath.c_str(), &fileSize);
		if (!fileData || fileSize == 0) {
			if (fileData) SDL_free(fileData);
			continue;
		}
		// Predecode to raw S16 PCM in background so track switches take <0.1ms (zero stb_vorbis setup/seek)
		MIX_Audio* rawAudio = DecodeOggBufferToRawAudio(fileData, fileSize);
		SDL_free(fileData);
		if (!rawAudio) {
			continue;
		}
		SDL_LockMutex(s_musicCacheMutex);
		auto existing = s_musicAudioCache.find(key);
		if (existing != s_musicAudioCache.end()) {
			if (existing->second) {
				s_retiredMusicAudio.push_back(existing->second);
			}
			existing->second = rawAudio;
		}
		else {
			s_musicAudioCache.emplace(key, rawAudio);
		}
		SDL_UnlockMutex(s_musicCacheMutex);
	}
	return 0;
}

MIX_Track* MixerMusicTrack()
{
	if (!s_mix) return nullptr;
	if (!s_switchMusicTrack) {
		s_switchMusicTrack = MIX_CreateTrack(s_mix);
	}
	return s_switchMusicTrack;
}
#endif

MIX_Mixer* MixerMixer()
{
	return s_mix;
}

namespace
{
FILE* s_dumpFile = nullptr;
long s_dumpFrames = 0;
short s_dumpPeak = 0;
int s_dumpWrites = 0;

void DumpHeader()
{
	if (!s_dumpFile)
		return;
	const unsigned long dataSize = (unsigned long) (s_dumpFrames * MIXER_CHANNELS * 2);
	unsigned char size[4];
	size[0] = (unsigned char) (dataSize + 36);
	size[1] = (unsigned char) ((dataSize + 36) >> 8);
	size[2] = (unsigned char) ((dataSize + 36) >> 16);
	size[3] = (unsigned char) ((dataSize + 36) >> 24);
	std::fseek(s_dumpFile, 4, SEEK_SET);
	std::fwrite(size, 1, 4, s_dumpFile);
	for (int i = 0; i < 4; ++i)
		size[i] = (unsigned char) (dataSize >> (8 * i));
	std::fseek(s_dumpFile, 40, SEEK_SET);
	std::fwrite(size, 1, 4, s_dumpFile);
	const unsigned long rate = MIXER_RATE;
	for (int i = 0; i < 4; ++i)
		size[i] = (unsigned char) (rate >> (8 * i));
	std::fseek(s_dumpFile, 24, SEEK_SET);
	std::fwrite(size, 1, 4, s_dumpFile);
	for (int i = 0; i < 4; ++i)
		size[i] = (unsigned char) ((rate * MIXER_CHANNELS * 2) >> (8 * i));
	std::fseek(s_dumpFile, 28, SEEK_SET);
	std::fwrite(size, 1, 4, s_dumpFile);
	std::fseek(s_dumpFile, 0, SEEK_END);
}

void DumpOpen()
{
	if (s_dumpFile)
		return;
	const char* path = std::getenv("OPENGROMADA_AUDIO_DUMP");
	if (!path || !*path)
		return;
	s_dumpFile = std::fopen(path, "wb");
	if (!s_dumpFile)
		return;
	unsigned char header[44] = {'R', 'I', 'F', 'F', 0,  0, 0,   0,   'W', 'A', 'V', 'E', 'f', 'm', 't',
								' ', 16,  0,   0,   0,  1, 0,   2,   0,   0,   0,   0,   0,   0,   0,
								0,   0,   4,   0,   16, 0, 'd', 'a', 't', 'a', 0,   0,   0,   0};
	std::fwrite(header, 1, sizeof(header), s_dumpFile);
}

void DumpWrite(const float* p_mix, int p_frames)
{
	if (!s_dumpFile)
		return;
	short buffer[1024];
	int offset = 0;
	while (p_frames > 0) {
		const int chunk = p_frames < 512 ? p_frames : 512;
		for (int i = 0; i < chunk * MIXER_CHANNELS; ++i) {
			const float value = p_mix[offset + i];
			const short sample = short(value < -1.0f ? -32767 : value > 1.0f ? 32767 : value * 32767.0f);
			buffer[i] = sample;
			if (sample > s_dumpPeak)
				s_dumpPeak = sample;
			else if (sample < -s_dumpPeak)
				s_dumpPeak = short(-sample);
		}
		std::fwrite(buffer, sizeof(short), size_t(chunk) * MIXER_CHANNELS, s_dumpFile);
		s_dumpFrames += chunk;
		if (++s_dumpWrites % 64 == 0)
			DumpHeader();
		p_mix += chunk * MIXER_CHANNELS;
		p_frames -= chunk;
	}
}

void DumpClose()
{
	if (!s_dumpFile)
		return;
	DumpHeader();
	std::fclose(s_dumpFile);
	s_dumpFile = nullptr;
	std::fprintf(stderr, "audio dump: frames=%ld peak=%d\n", s_dumpFrames, int(s_dumpPeak));
}
}

const int MIXER_QUEUE_MS = 80;

const int MIXER_CHUNK_FRAMES = 512;

const int MIXER_FRAME_BYTES = MIXER_CHANNELS * (int) sizeof(float);

SOUND_SAMPLE::SOUND_SAMPLE(short* p_pcm, int p_frames, int p_channels, int p_rate)
{
	m_pcm = p_pcm;
	m_frames = p_frames;
	m_channels = p_channels;
	m_rate = p_rate;
	m_refs = 1;
}

SOUND_SAMPLE::~SOUND_SAMPLE()
{
	delete[] m_pcm;
}

void SOUND_SAMPLE::Release()
{
	if (--m_refs <= 0) {
		delete this;
	}
}

int SOUND_SAMPLE::Mix(float* p_out, int p_frames, double* p_pos, int p_loop, float p_left, float p_right) const
{
	if (m_frames <= 0) {
		return 0;
	}

	const double step = (double) m_rate / MIXER_RATE;
	const double scale = 1.0 / 32768.0;
	double pos = *p_pos;
	float* out = p_out;

	for (int i = 0; i < p_frames; ++i) {
		if (pos >= m_frames) {
			if (!p_loop) {
				*p_pos = pos;
				return 0;
			}
			do {
				pos -= m_frames;
			} while (pos >= m_frames);
		}

		int index = (int) pos;
		double frac = pos - index;
		int next = index + 1;
		if (next >= m_frames) {
			next = p_loop ? 0 : index;
		}

		const short* a = m_pcm + index * m_channels;
		const short* b = m_pcm + next * m_channels;
		double left = a[0] + (b[0] - a[0]) * frac;
		double right = m_channels > 1 ? a[1] + (b[1] - a[1]) * frac : left;

		*out++ += (float) (left * scale) * p_left;
		*out++ += (float) (right * scale) * p_right;
		pos += step;
	}

	*p_pos = pos;
	return 1;
}

float Mixer_Gain(int p_centibels)
{
	if (p_centibels >= 0) {
		return 1.0f;
	}

	if (p_centibels <= -10000) {
		return 0.0f;
	}
	return powf(10.0f, (float) p_centibels / 2000.0f);
}

int Mixer_Open()
{
	if (s_mix) {
		return 0;
	}
#ifdef __SWITCH__
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
#endif
	if (!MIX_Init()) {
		return 1;
	}
#ifdef __SWITCH__
	SDL_AudioSpec want{SDL_AUDIO_S16, 2, 48000};
	s_mix = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want);
	if (!s_mix) {
		s_mix = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
	}
#else
	s_mix = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
#endif
	if (!s_mix) {
		MIX_Quit();
		return 1;
	}
#ifdef __SWITCH__
	MIX_SetMixerGain(s_mix, 0.85f);
	s_musicPreloadStop = false;
	if (!s_musicCacheMutex) {
		s_musicCacheMutex = SDL_CreateMutex();
	}
	if (s_musicCacheMutex && !s_musicPreloadThread) {
		s_musicPreloadThread = SDL_CreateThread(PreloadSwitchMusicThread, "MusicPreload", nullptr);
	}
#endif
	s_paused = 0;
	return 0;
}

void Mixer_Close()
{
	if (!s_mix) {
		return;
	}
#ifdef __SWITCH__
	s_musicPreloadStop = true;
	if (s_musicPreloadThread) {
		SDL_WaitThread(s_musicPreloadThread, nullptr);
		s_musicPreloadThread = nullptr;
	}
	if (s_switchMusicTrack) {
		MIX_StopTrack(s_switchMusicTrack, 0);
		MIX_DestroyTrack(s_switchMusicTrack);
		s_switchMusicTrack = nullptr;
	}
	if (s_musicCacheMutex) {
		SDL_LockMutex(s_musicCacheMutex);
	}
	for (auto& entry : s_musicAudioCache) {
		if (entry.second)
			MIX_DestroyAudio(entry.second);
	}
	s_musicAudioCache.clear();
	for (MIX_Audio* retired : s_retiredMusicAudio) {
		if (retired)
			MIX_DestroyAudio(retired);
	}
	s_retiredMusicAudio.clear();
#endif
	for (auto& entry : s_sampleAudio) {
		if (entry.second)
			MIX_DestroyAudio(entry.second);
	}
	s_sampleAudio.clear();
	for (auto& entry : s_musicFileCache) {
		if (entry.second.first)
			SDL_free(entry.second.first);
	}
	s_musicFileCache.clear();
#ifdef __SWITCH__
	if (s_musicCacheMutex) {
		SDL_UnlockMutex(s_musicCacheMutex);
		SDL_DestroyMutex(s_musicCacheMutex);
		s_musicCacheMutex = nullptr;
	}
#endif
	MIX_DestroyMixer(s_mix);
	s_mix = nullptr;
	MIX_Quit();
	s_paused = 0;
}

void Mixer_Pause()
{
	if (!s_mix || s_paused)
		return;
	s_paused = 1;
	MIX_PauseAllTracks(s_mix);
}

void Mixer_Resume()
{
	if (!s_mix || !s_paused)
		return;
	s_paused = 0;
	MIX_ResumeAllTracks(s_mix);
}

void Mixer_Pump(SFXBUFFER*, int, MUSIC*, SFXBUFFER&)
{
}

void* MixerPlaySample(SOUND_SAMPLE* p_sample, int p_pan, int p_volume, int p_loop)
{
	if (!s_mix || !p_sample || !p_sample->m_pcm || p_sample->m_frames <= 0)
		return nullptr;
	MIX_Audio* audio = nullptr;
	auto found = s_sampleAudio.find(p_sample);
	if (found != s_sampleAudio.end()) {
		audio = found->second;
	}
	else {
		SDL_AudioSpec spec{SDL_AUDIO_S16, p_sample->m_channels, p_sample->m_rate};
		audio = MIX_LoadRawAudio(
			s_mix,
			p_sample->m_pcm,
			size_t(p_sample->m_frames) * p_sample->m_channels * sizeof(short),
			&spec
		);
		if (!audio)
			return nullptr;
		s_sampleAudio[p_sample] = audio;
	}
	MIX_Track* track = MIX_CreateTrack(s_mix);
	if (!track)
		return nullptr;
	if (std::getenv("OPENGROMADA_AUDIO_PROBE") && p_sample->m_pcm) {
		int peak = 0;
		const int count = p_sample->m_frames * p_sample->m_channels;
		for (int i = 0; i < count; ++i) {
			const int value = p_sample->m_pcm[i];
			if (value > peak)
				peak = value;
			else if (-value > peak)
				peak = -value;
		}
		std::fprintf(
			stderr,
			"audio probe: sample frames=%d channels=%d rate=%d loop=%d peak=%d\n",
			p_sample->m_frames,
			p_sample->m_channels,
			p_sample->m_rate,
			p_loop,
			peak
		);
	}
	MIX_SetTrackAudio(track, audio);
	const float gain = Mixer_Gain(p_volume);
	float left = p_pan > 0 ? gain * Mixer_Gain(-p_pan) : gain;
	float right = p_pan < 0 ? gain * Mixer_Gain(p_pan) : gain;
	MIX_StereoGains gains{left, right};
	MIX_SetTrackStereo(track, &gains);
	MIX_SetTrackGain(track, 1.0f);
	SDL_PropertiesID props = SDL_CreateProperties();
	if (props) {
		SDL_SetNumberProperty(props, MIX_PROP_PLAY_LOOPS_NUMBER, p_loop ? -1 : 0);
		MIX_PlayTrack(track, props);
		SDL_DestroyProperties(props);
	}
	else {
		MIX_PlayTrack(track, 0);
	}
	return track;
}

void MixerUpdateSample(void* p_track, int p_pan, int p_volume)
{
	if (!p_track)
		return;
	MIX_Track* track = static_cast<MIX_Track*>(p_track);
	const float gain = Mixer_Gain(p_volume);
	float left = p_pan > 0 ? gain * Mixer_Gain(-p_pan) : gain;
	float right = p_pan < 0 ? gain * Mixer_Gain(p_pan) : gain;
	MIX_StereoGains gains{left, right};
	MIX_SetTrackStereo(track, &gains);
	MIX_SetTrackGain(track, 1.0f);
}

void MixerStopSample(void* p_track)
{
	if (!p_track)
		return;
	MIX_Track* track = static_cast<MIX_Track*>(p_track);
	MIX_StopTrack(track, 0);
	MIX_DestroyTrack(track);
}

int MixerSamplePlaying(void* p_track)
{
	if (!p_track)
		return 0;
	return MIX_TrackPlaying(static_cast<MIX_Track*>(p_track)) ? 1 : 0;
}

MIX_Audio* MixerLoadMusicAudio(const char* p_name)
{
	if (!s_mix || !p_name || !*p_name)
		return nullptr;
	const std::string absolute = std::string(Platform_BasePath()) + p_name;
	MIX_Audio* audio = nullptr;
#ifdef __SWITCH__
	// Instant O(1) lookup of predecoded raw S16 MIX_Audio* from RAM cache BEFORE touching SD card
	std::string key = NormalizeMusicCacheKey(absolute);
	if (s_musicCacheMutex) {
		SDL_LockMutex(s_musicCacheMutex);
		auto hit = s_musicAudioCache.find(key);
		if (hit != s_musicAudioCache.end()) {
			audio = hit->second;
		}
		SDL_UnlockMutex(s_musicCacheMutex);
	}
	if (audio) {
		return audio;
	}
	const char* resolved = Platform_ResolvePath(absolute.c_str());
	key = NormalizeMusicCacheKey(resolved);
	if (s_musicCacheMutex) {
		SDL_LockMutex(s_musicCacheMutex);
		auto hit = s_musicAudioCache.find(key);
		if (hit != s_musicAudioCache.end()) {
			audio = hit->second;
		}
		SDL_UnlockMutex(s_musicCacheMutex);
	}
	if (!audio) {
		size_t fileSize = 0;
		void* fileData = SDL_LoadFile(resolved, &fileSize);
		if (fileData && fileSize > 0) {
			// Fast non-blocking fallback if background predecode hasn't finished this track yet
			MIX_Audio* loaded = MIX_LoadAudioNoCopy(s_mix, fileData, fileSize, true);
			if (!loaded) {
				SDL_free(fileData);
			}
			else {
				if (s_musicCacheMutex) SDL_LockMutex(s_musicCacheMutex);
				auto existing = s_musicAudioCache.find(key);
				if (existing == s_musicAudioCache.end()) {
					s_musicAudioCache.emplace(key, loaded);
					audio = loaded;
				}
				else {
					MIX_DestroyAudio(loaded);
					audio = existing->second;
				}
				if (s_musicCacheMutex) SDL_UnlockMutex(s_musicCacheMutex);
			}
		}
		else if (fileData) {
			SDL_free(fileData);
		}
	}
#else
	const char* resolved = Platform_ResolvePath(absolute.c_str());
#endif
	if (!audio) {
		audio = MIX_LoadAudio(s_mix, resolved, false);
	}
	if (!audio && Sound) {
		STRING nameStr(p_name);
		SOUND_SAMPLE* sample = Sound->CreateOggSample(&nameStr);
		if (sample && sample->m_pcm && sample->m_frames > 0) {
			SDL_AudioSpec spec{SDL_AUDIO_S16, sample->m_channels, sample->m_rate};
			audio = MIX_LoadRawAudio(
				s_mix,
				sample->m_pcm,
				size_t(sample->m_frames) * sample->m_channels * sizeof(short),
				&spec
			);
			sample->Release();
		}
	}
	if (std::getenv("OPENGROMADA_AUDIO_PROBE")) {
		std::fprintf(stderr, "audio probe: music %s %s\n", audio ? "loaded" : "FAILED", resolved);
	}
	return audio;
}
