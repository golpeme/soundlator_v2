#include "snd/audio.h"
#include <AL/al.h>
#include <AL/alc.h>
#include "third_party/dr_wav.h"

namespace snd {
	namespace {
		void freeSource(std::uint32_t source) {
			alSourceStop(source);
			alDeleteSources(1, &source);
		}
	}
	// ---------------------------------------------------------------------------
	// destructor
	// ---------------------------------------------------------------------------
	Audio::~Audio() {
		//al comprobar is_init desde shutdown no pasa nada si se llama a mano
		//y luego se llaama al constructor automaticamente
		//es una guarda por si se me olvida el shutdown
		shutdown();
	}


	// ---------------------------------------------------------------------------
	// globals
	// ---------------------------------------------------------------------------
	void Audio::setMasterGain(float gain) {
		alListenerf(AL_GAIN, gain);
	}

	void Audio::setListenerPos(const Vec3f& pos) {
		alListener3f(AL_POSITION, pos.x, pos.y, pos.z);
	}

	// ---------------------------------------------------------------------------
	// pipeline
	// ---------------------------------------------------------------------------

	//returns true if init went well, false otherwise
	bool Audio::init() {
		if (is_init_) {
			lastError_ = "Device already initialized";
			return false;
		}
		//nullptr here takes default dev
		snd_device_ = alcOpenDevice(nullptr);
		if (!snd_device_) {
			lastError_ = "Null device";
			snd_device_ = nullptr;
			return false;
		}

		snd_context_ = alcCreateContext(snd_device_, nullptr);
		if (!snd_context_) {
			alcCloseDevice(snd_device_);
			lastError_ = "alcCreateContext failed";
			snd_context_ = nullptr;
			snd_device_ = nullptr;
			return false;
		}

		ALCboolean current_ctxt = alcMakeContextCurrent(snd_context_);
		if (ALC_FALSE == current_ctxt) {
			alcDestroyContext(snd_context_);
			alcCloseDevice(snd_device_);
			snd_context_ = nullptr;
			snd_device_ = nullptr;
			lastError_ = "alcMakeContextCurrent failed";
			return false;
		}
		is_init_ = true;

		lastError_.clear();
		return true;
	}

	void Audio::shutdown() {
		if (is_init_) {
			for (auto& [id, voice] : voices_) {
				freeSource(voice.source);
			}

			if (branch_source_ != 0) {
				alSourceStop(branch_source_);
				alSourcei(branch_source_, AL_BUFFER, 0);
				alDeleteSources(1, &branch_source_);
				branch_source_ = 0;
			}
			branches_.clear();
			current_ = kNoSegment;
			queued_ = kNoSegment;
			branching_playing_ = false;

			for (auto& [id, sound] : sounds_) {
				alDeleteBuffers(1, &sound.buffer);
			}
			voices_.clear();
			sounds_.clear();
			layers_.clear();
			layering_playing_ = false;
			alcMakeContextCurrent(nullptr);
			alcDestroyContext(snd_context_);
			ALCboolean is_closed = alcCloseDevice(snd_device_);
			snd_context_ = nullptr;
			snd_device_ = nullptr;
			if (!is_closed) lastError_ = "Cannot close device";
			is_init_ = false;
		}
	}

	void Audio::update(float dt) {
		if (!is_init_) return;
		if (dt < 0.0f) return;
		updateBranching();

		for (auto iter = voices_.begin(); iter != voices_.end();) {
			Voice& voice = iter->second;

			if (voice.paused) {
				iter++;
				continue;
			}

			//fade
			FadeState& fade = voice.fade;
			if (fade.active) {
				fade.elapsed += dt;
				float progress = fade.elapsed / fade.duration;
				if (progress > 1.0f) progress = 1.0f;

				float fade_gain = fade.from + (fade.targetGain - fade.from) * progress;
				alSourcef(voice.source, AL_GAIN, fade_gain);
				voice.gain = fade_gain;

				if (progress >= 1.0f) {
					fade.active = false;
					if (fade.stopWhenDone) {
						freeSource(voice.source);
						iter = voices_.erase(iter);
						continue;
					}
				}
			}


			ALint state = 0;
			alGetSourcei(voice.source, AL_SOURCE_STATE, &state);
			if (state == AL_STOPPED) {
				freeSource(voice.source);
				iter = voices_.erase(iter);
				continue;
			}

			iter++;
		}
	}

	const std::string& Audio::lastError() const {
		return lastError_;
	}

	// ---------------------------------------------------------------------------
	// sonidos
	// ---------------------------------------------------------------------------
	Audio::SoundId Audio::loadSoundFromFile(const std::string& filename) {
		if (!is_init_) {
			lastError_ = "Not init";
			return 0;
		}
		unsigned int channels = 0;
		unsigned int sampleRate = 0;
		drwav_uint64 frames = 0;

		drwav_int16* file = drwav_open_file_and_read_pcm_frames_s16(filename.c_str(), &channels, &sampleRate, &frames, nullptr);
		if (file == nullptr) {
			lastError_ = "cannot open: " + filename;
			//drwav_free(file, nullptr);
			return 0;
		}

		ALenum ch_al = AL_NONE;
		if (channels == 1) ch_al = AL_FORMAT_MONO16;
		if (channels == 2) ch_al = AL_FORMAT_STEREO16;
		if (ch_al == AL_NONE) {
			lastError_ = "bad ALenum channels";
			drwav_free(file, nullptr);
			return 0;
		}

		ALuint buffer = 0;
		ALenum err = alGetError();
		alGenBuffers(1, &buffer);
		err = alGetError();
		if (err != AL_NO_ERROR) {
			drwav_free(file, nullptr);
			lastError_ = std::string("alGenBuffers failed: ") + alGetString(err);
			return 0;
		}

		ALsizei bytes = static_cast<ALsizei>(frames * channels * sizeof(drwav_int16));
		alBufferData(buffer, ch_al, file, bytes, static_cast<ALsizei>(sampleRate));
		err = alGetError();
		if (err != AL_NO_ERROR) {
			drwav_free(file, nullptr);
			alDeleteBuffers(1, &buffer);
			lastError_ = std::string("alBufferData failed: ") + alGetString(err);
			return 0;
		}
		
		drwav_free(file, nullptr);

		float duration = static_cast<float>(frames) / sampleRate;

		Sound sound;
		sound.buffer = buffer;
		sound.channels = static_cast<int>(channels);
		sound.duration = duration;

		SoundId id = next_soundId_++;

		sounds_[id] = sound;

		return id;
	}

	// ---------------------------------------------------------------------------
	// synth
	// ---------------------------------------------------------------------------
	Audio::SoundId Audio::createSound(const float* samples, std::size_t frames, int channels, int sample_rate) {
		if (!is_init_) {
			lastError_ = "createSound: not init";
			return 0;
		}
		if (samples == nullptr || frames == 0 || sample_rate <= 0) {
			lastError_ = "createSound: bad params";
			return 0;
		}
		ALenum format = AL_NONE;
		if (channels == 1) format = AL_FORMAT_MONO16;
		if (channels == 2) format = AL_FORMAT_STEREO16;
		if (format == AL_NONE) {
			lastError_ = "createSound: bad channels";
			return 0;
		}

		//float [-1, 1] -> signed 16 bit (clamped so out of range values don't wrap around)
		const std::size_t count = frames * static_cast<std::size_t>(channels);
		std::vector<std::int16_t> pcm(count);
		for (std::size_t i = 0; i < count; ++i) {
			float sample = samples[i];
			if (sample > 1.0f) sample = 1.0f;
			if (sample < -1.0f) sample = -1.0f;
			pcm[i] = static_cast<std::int16_t>(sample * 32767.0f);
		}

		ALuint buffer = 0;
		alGetError();
		alGenBuffers(1, &buffer);
		if (alGetError() != AL_NO_ERROR) {
			lastError_ = "createSound: alGenBuffers failed";
			return 0;
		}

		alBufferData(buffer, format, pcm.data(), static_cast<ALsizei>(count * sizeof(std::int16_t)), sample_rate);
		ALenum err = alGetError();
		if (err != AL_NO_ERROR) {
			alDeleteBuffers(1, &buffer);
			lastError_ = std::string("createSound: alBufferData failed: ") + alGetString(err);
			return 0;
		}

		Sound sound;
		sound.buffer = buffer;
		sound.channels = channels;
		sound.duration = static_cast<float>(frames) / static_cast<float>(sample_rate);

		SoundId id = next_soundId_++;
		sounds_[id] = sound;
		return id;
	}

	Audio::SoundId Audio::createSoundFromFunction(WaveFn fn, const void* params, float duration, int sample_rate) {
		if (fn == nullptr || duration <= 0.0f || sample_rate <= 0) {
			lastError_ = "createSoundFromFunction: bad params";
			return 0;
		}
		const std::size_t frames = static_cast<std::size_t>(duration * static_cast<float>(sample_rate));
		std::vector<float> samples(frames);
		for (std::size_t i = 0; i < frames; ++i) {
			const float t = static_cast<float>(static_cast<double>(i) / sample_rate);   //time in seconds of sample i
			samples[i] = fn(t, params);
		}
		return createSound(samples.data(), frames, 1, sample_rate);
	}

	bool Audio::updateSound(SoundId sound, const float* samples, std::size_t frames, int channels, int sample_rate) {
		return false;
	}

	void Audio::unloadSound(SoundId id) {
		auto sound_iter = sounds_.find(id);
		if (sound_iter == sounds_.end()) {
			lastError_ = "Sound couldn't be unloaded";
			return;
		}
		for (const Layer& layer : layers_) {
			if (layer.sound == id) {
				lastError_ = "Sound couldn't be unloaded, in use by layering";
				return;
			}
		}

		for (auto iter = voices_.begin(); iter != voices_.end();) {
			if (iter->second.sound == id) {
				freeSource(iter->second.source);
				iter = voices_.erase(iter);
			}else {
				iter++;
			}
		}
		ALenum err = alGetError();
		alDeleteBuffers(1, &sound_iter->second.buffer);
		err = alGetError();

		if (err != AL_NO_ERROR) {
			lastError_ = std::string("alDeleteBuffers failed: ") + alGetString(err);
			return;
		}
		sounds_.erase(sound_iter);
	}

	float Audio::soundDuration(SoundId id) const {
		auto iter = sounds_.find(id);
		if (iter == sounds_.end()) return 0.0f;
		return iter->second.duration;
	}

	// ---------------------------------------------------------------------------
	// voices
	// ---------------------------------------------------------------------------
	Audio::VoiceId Audio::play(SoundId id, const PlayParams& params) {
		auto iter = sounds_.find(id);
		if(iter == sounds_.end()){
			lastError_ = "SoundID not found";
			return 0;
		}
		if (params.pitch <= 0 || params.gain < 0) {
			lastError_ = "bad params";
			return 0;
		}

		ALuint source = 0;
		ALenum err = alGetError();
		alGenSources(1, &source);
		err = alGetError();
		if (err != AL_NO_ERROR) {
			lastError_ = std::string("No free sources: ") + alGetString(err);
			return 0;
		}

		alSourcei(source, AL_BUFFER, static_cast<ALint>(iter->second.buffer));

		alSourcef(source, AL_GAIN, params.gain);
		alSourcef(source, AL_PITCH, params.pitch);
		alSourcei(source, AL_LOOPING, params.loop ? AL_TRUE : AL_FALSE);

		if (!params.startPaused) alSourcePlay(source);
		err = alGetError();
		if (err != AL_NO_ERROR) {
			lastError_ = std::string("Error at play: ") + alGetString(err);
			alDeleteSources(1, &source);
			return 0;
		}

		Voice voice;
		voice.source = source;
		voice.sound = id;
		voice.gain = params.gain;
		voice.paused = params.startPaused;

		VoiceId vId = next_voiceId_++;
		voices_[vId] = voice;

		return vId;
	}

	void Audio::stop(VoiceId id) {
		auto iter = voices_.find(id);
		if (iter != voices_.end()) {
			freeSource(iter->second.source);
			voices_.erase(iter);
		}
	}

	void Audio::pause(VoiceId id) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		if (iter->second.paused) return;
		alSourcePause(iter->second.source);
		iter->second.paused = true;
	}

	void Audio::resume(VoiceId id) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		if (!iter->second.paused) return;
		alSourcePlay(iter->second.source);
		iter->second.paused = false;
	}

	void Audio::setGain(VoiceId id, float gain) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		if (gain < 0) {
			lastError_ = "bad gain";
			return;
		}
		iter->second.gain = gain;
		iter->second.fade.active = false;
		alSourcef(iter->second.source, AL_GAIN, gain);
	}

	void Audio::setPitch(VoiceId id, float pitch) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		if (pitch <= 0) {
			lastError_ = "bad pitch";
			return;
		}
		alSourcef(iter->second.source, AL_PITCH, pitch);
	}

	void Audio::setLooping(VoiceId id, bool loop) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		alSourcei(iter->second.source, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
	}

	void Audio::setPosition(VoiceId id, const Vec3f& pos) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) return;
		alSource3f(iter->second.source, AL_POSITION, pos.x, pos.y, pos.z);
	}

	bool Audio::isPlaying(VoiceId id) const {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) {
			return false;
		}

		ALint state = 0;

		alGetSourcei(iter->second.source, AL_SOURCE_STATE, &state);

		return state == AL_PLAYING;
	}

	bool Audio::isValid(VoiceId id) const {
		return voices_.find(id) != voices_.end();
	}

	// ---------------------------------------------------------------------------
	// fx
	// ---------------------------------------------------------------------------
	void Audio::fadeTo(VoiceId id, float gain, float duration, bool stop_when_done) {
		auto iter = voices_.find(id);
		if (iter == voices_.end()) {
			lastError_ = "Couldn't find voice in fadeto";
			return;
		}
		if (gain < 0.0f) {
			lastError_ = "fadeTo: bad gain";
			return;
		}
		if (duration <= 0.0f) {
			setGain(id, gain);
			if (stop_when_done) {
				stop(id);
			}
		}
		else {
			FadeState& fade = iter->second.fade;
			fade.from = iter->second.gain;
			fade.targetGain = gain;
			fade.duration = duration;
			fade.elapsed = 0.0f;
			fade.stopWhenDone = stop_when_done;
			fade.active = true;
		}

	}

	void Audio::crossFade(VoiceId id_from, VoiceId id_to, float duration, float target_gain) {
		auto iter_from = voices_.find(id_from);
		auto iter_to = voices_.find(id_to);
		if (iter_from == voices_.end()) {
			lastError_ = "bad crossfade voice origin";
			return;
		}
		if (iter_to == voices_.end()) {
			lastError_ = "bad crossfade voice dest";
			return;
		}
		if (id_from == id_to) {
			lastError_ = "cannot crossfade same voices";
			return;
		}
		if (target_gain < 0) {
			lastError_ = "bad targetgain for crossfade";
			return;
		}
		if (iter_to->second.paused) {
			setGain(id_to, 0.0f);
			resume(id_to);
		}
		fadeTo(id_from, 0.0f, duration, true);
		fadeTo(id_to, target_gain, duration);
	}

	bool Audio::initLayering(const std::vector<std::string>& paths) {
		std::vector<Layer> loaded;
		
		if (!layers_.empty()) {
			lastError_ = "initLayering: layering already initialised";
			return false;
		}
		if (paths.empty()) {
			lastError_ = "initLayering: paths empty";
			return false;
		}
		if (paths.size() > kMaxLayers) {
			lastError_ = "initLayering: too many layers";
			return false;
		}

		loaded.reserve(kMaxLayers);

		PlayParams params;
		params.loop = true;
		params.pitch = 1.0f;
		params.startPaused = true;
		params.gain = 0.0f;


		for (const std::string& path : paths) {
			Layer layer; 
			layer.sound = loadSoundFromFile(path);
			if (layer.sound == 0) {
				lastError_ = "initLayering: failed loading " + path + ": " + lastError_;
				for (const Layer& loadedLayer : loaded) {
					stop(loadedLayer.voice);
					unloadSound(loadedLayer.sound);
				}
				loaded.clear();
				return false;
			}

			layer.voice = play(layer.sound, params);
			if (layer.voice == 0) {
				lastError_ = "initLayering: failed playing " + path + ": " + lastError_;
				unloadSound(layer.sound);
				for (const Layer& loadedLayer : loaded) {
					stop(loadedLayer.voice);
					unloadSound(loadedLayer.sound);
				}
				loaded.clear();
				return false;
			}
			layer.enabled = false;
			layer.gain = 1.0f;
			loaded.push_back(layer);
		}

		layers_ = std::move(loaded);

		for (auto layers : layers_) {
			resume(layers.voice);
			layers.gain = 1;
		}

		return true;
	}

	void Audio::setLayerEnabled(std::size_t index, bool enabled, float fade_time) {
		if (index >= layers_.size()) {
			lastError_ = "setLayerEnabled: invalid layer index";
			return;
		}

		Layer& layer = layers_[index];
		if (layer.enabled == enabled) return;   // already in that state

		layer.enabled = enabled;
		float target = enabled ? layer.gain : 0.0f;
		fadeTo(layer.voice, target, fade_time, false);   // never stop: the voice must keep looping
	}

	std::size_t Audio::layerCount() const {
		return layers_.size();
	}

	bool Audio::isLayerEnabled(std::size_t index) const {
		if (index >= layers_.size()) return false;
		return layers_[index].enabled;
	}

	// ---------------------------------------------------------------------------
	// branching
	// ---------------------------------------------------------------------------
	bool Audio::initBranching(const std::vector<BranchSegmentDesc>& segments) {
		if (!is_init_) {
			lastError_ = "initBranching: not init";
			return false;
		}
		if (!branches_.empty()) {
			lastError_ = "initBranching: branching already initialised";
			return false;
		}
		if (segments.empty()) {
			lastError_ = "initBranching: no segments";
			return false;
		}
		//validate the graph before loading anything
		for (const BranchSegmentDesc& desc : segments) {
			if (desc.next >= segments.size()) {
				lastError_ = "initBranching: bad next index in " + desc.path;
				return false;
			}
		}

		std::vector<Branch> loaded;
		loaded.reserve(segments.size());
		bool ok = true;
		ALint ref_freq = 0;
		ALint ref_channels = 0;

		for (const BranchSegmentDesc& desc : segments) {
			Branch branch;
			branch.sound = loadSoundFromFile(desc.path);
			if (branch.sound == 0) {
				lastError_ = "initBranching: failed loading " + desc.path + ": " + lastError_;
				ok = false;
				break;
			}
			branch.next = desc.next;
			branch.song = desc.song;
			loaded.push_back(branch);

			//every buffer in an openal queue must have the same format
			ALint freq = 0;
			ALint channels = 0;
			ALuint buffer = sounds_[branch.sound].buffer;
			alGetBufferi(buffer, AL_FREQUENCY, &freq);
			alGetBufferi(buffer, AL_CHANNELS, &channels);
			if (loaded.size() == 1) {
				ref_freq = freq;
				ref_channels = channels;
			}
			else if (freq != ref_freq || channels != ref_channels) {
				lastError_ = "initBranching: format mismatch in " + desc.path;
				ok = false;
				break;
			}
		}

		ALuint source = 0;
		if (ok) {
			alGetError();
			alGenSources(1, &source);
			if (alGetError() != AL_NO_ERROR) {
				lastError_ = "initBranching: no free sources";
				ok = false;
			}
		}

		if (!ok) {
			for (const Branch& branch : loaded) {
				unloadSound(branch.sound);
			}
			return false;
		}

		alSourcei(source, AL_LOOPING, AL_FALSE);	//looping is done by queueing the same segment again

		branches_ = std::move(loaded);
		branch_source_ = source;
		current_ = kNoSegment;
		queued_ = kNoSegment;
		requested_song_ = branches_[0].song;
		branching_playing_ = false;
		return true;
	}

	bool Audio::plaayBranching() {
		if (branches_.empty()) {
			lastError_ = "playBranching: branching not initialised";
			return false;
		}
		if (branching_playing_) return true;

		std::size_t start = firstBranchOfSong(requested_song_);
		ALuint buffer = branchBuffer(start);

		alGetError();
		alSourceQueueBuffers(branch_source_, 1, &buffer);
		alSourcePlay(branch_source_);
		ALenum err = alGetError();
		if (err != AL_NO_ERROR) {
			lastError_ = std::string("playBranching: ") + alGetString(err);
			alSourceStop(branch_source_);
			alSourcei(branch_source_, AL_BUFFER, 0);
			return false;
		}

		current_ = start;
		queued_ = kNoSegment;
		branching_playing_ = true;
		return true;
	}

	void Audio::stopBranching(){
		if (branch_source_ == 0) return;
		alSourceStop(branch_source_);
		alSourcei(branch_source_, AL_BUFFER, 0);	//stopped source -> empties the whole queue
		current_ = kNoSegment;
		queued_ = kNoSegment;
		branching_playing_ = false;
	}

	void Audio::requestSong(std::size_t song){
		if (firstBranchOfSong(song) == kNoSegment) {
			lastError_ = "requestSong: unknown song";
			return;
		}
		requested_song_ = song;
	}

	void Audio::updateBranching() {
		if (!branching_playing_) return;

		//drop the buffers that already finished -> queued segment becomes the current one
		ALint processed = 0;
		alGetSourcei(branch_source_, AL_BUFFERS_PROCESSED, &processed);
		while (processed > 0) {
			ALuint done = 0;
			alSourceUnqueueBuffers(branch_source_, 1, &done);
			if (queued_ != kNoSegment) {
				current_ = queued_;
				queued_ = kNoSegment;
			}
			--processed;
		}

		//the queue ran dry, restart it
		ALint state = 0;
		alGetSourcei(branch_source_, AL_SOURCE_STATE, &state);
		if (state != AL_PLAYING) {
			std::size_t next = pickNextSegment();
			ALuint buffer = branchBuffer(next);
			alSourceQueueBuffers(branch_source_, 1, &buffer);
			alSourcePlay(branch_source_);
			current_ = next;
			queued_ = kNoSegment;
			return;
		}

		//queue the next segment just before the current one ends
		if (queued_ == kNoSegment) {
			ALfloat offset = 0.0f;
			alGetSourcef(branch_source_, AL_SEC_OFFSET, &offset);
			float remaining = soundDuration(branches_[current_].sound) - offset;
			if (remaining < kQueueLookahead) {
				std::size_t next = pickNextSegment();
				ALuint buffer = branchBuffer(next);
				alSourceQueueBuffers(branch_source_, 1, &buffer);
				queued_ = next;
			}
		}
	}

	std::size_t Audio::pickNextSegment() const {
		const Branch& branch = branches_[current_];
		if (branch.next != current_) return branch.next;          //intro -> its loop, always
		if (branch.song != requested_song_) {
			return firstBranchOfSong(requested_song_);      //loop -> entry of the requested song
		}
		return current_;                                     //keep looping
	}

	std::size_t Audio::firstBranchOfSong(std::size_t song) const {
		for (std::size_t i = 0; i < branches_.size(); ++i) {
			if (branches_[i].song == song) return i;
		}
		return kNoSegment;
	}

	std::uint32_t Audio::branchBuffer(std::size_t index) const {
		auto iter = sounds_.find(branches_[index].sound);
		if (iter == sounds_.end()) return 0;
		return iter->second.buffer;
	}

	float Audio::branchSegmentDuration() const {
		if (!branching_playing_ || current_ == kNoSegment) return 0.0f;
		return soundDuration(branches_[current_].sound);
	}

	float Audio::branchTimeLeft() const {
		if (!branching_playing_ || current_ == kNoSegment) return 0.0f;
		ALfloat offset = 0.0f;
		alGetSourcef(branch_source_, AL_SEC_OFFSET, &offset);
		float left = branchSegmentDuration() - offset;
		return left > 0.0f ? left : 0.0f;
	}

} // namespace snd