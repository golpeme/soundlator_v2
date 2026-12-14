/**
 * @file audio.h
 * @brief Audio module of soundlator, a thin abstracion layer over OpenAL
 *
 *
 * @details
 * Wraps an OpenAL device/context and exposes a small id-based API:
 * **Sounds** (SoundId): inmutable audio data living in an OpenAL buffer
 * loaded from a WAV file, built from raw samples or synthetised from a mathematic function
 * **Voices** (VoiceId): playing instances of a sound, each built from an OpenAL source.
 *
 * On top of that, soundlator implements adaptive music fx:
 * crossfading, layering and branching
 *
 * @note Only WAV files are supported (decoded using dr_wav). Do not use any other audio format
 * Future implementations: function creation for synthetising audio mid execution, FMOD backend
 * and a more advanced UI with ImPlot for viewing soundwaves
 *
 * @author Manuel golpe <golpeme@esat-alumni.com>
 * @date 2026
 */
#pragma once

#include <cstdint>
#include <unordered_map>
#include <string>
#include <vector>
#include <AL/alc.h>

//NO USAR FLAC
namespace snd {

/**
 * @brief Minimal 3D vector used for sound and listener positions
 */
struct Vec3f {
	float x = 0.0f; ///< X Coordinate (width)
	float y = 0.0f; ///< Y Coordinate (height)
	float z = 0.0f; ///< Z Coordinate (depth)
};

/**
 * @brief Audio engine: owns the OpenAL device, every loaded sound and active voice
 *
 * @details
 * Use example:
 * @code
 * snd::Audio audio;
 * if (!audio.init()) { log(audio.lastError()); }
 *
 * snd::Audio::SoundId shot = audio.loadSoundFromFile("assets/shot.wav");
 * snd::Audio::VoiceId v = audio.play(shot, { .gain = 0.8f });
 *
 * while (running) {
 *     audio.update(dt);   // advances fades, branching and reclaims finished voices
 * }
 * audio.shutdown();
 * @endcode
 *
 * Ids are plain integers, **0 is an invalid id** and is returned on failure.
 * When something fails, a description of said failure is stored in a string and
 * can be read calling the function lastError()
 *
 * The class cannot be copied because it owns OpenAL resources
 *
 */
class Audio {
public:
	/**
	 * @brief Builds an unitialised engine. Always call init() before using it
	 */
	Audio() = default;
	/**
	 * @brief Deleted, the engine owns OpenAL resources so it cannot be copied
	 */
	Audio(const Audio&) = delete;
	/**
	 * @brief Calls shutdown(), this way forgetting to call shutdown remains memory safe
	 */
	~Audio();
	/**
	 * @brief Deleted, the engine owns OpenAL resources so it cannot be copied
	 */
	Audio& operator=(const Audio&) = delete;


	//sonido como dato
	using SoundId = std::uint32_t; ///< Handle to a loaded sound (audio data)
	//sonido en reproduccion
	using VoiceId = std::uint32_t; ///< Handle to a playing instance of a sound

	/**
	 * @brief Initial playback settings for play()
	 */
	struct PlayParams {
		float gain = 1.0f;          ///< initial volume (0 = silent, 1 = original)
		float pitch = 1.0f;         ///< playback speed multiplier (> 0)
		bool loop = false;          ///< restart when the end is reached
		bool startPaused = false;   ///< create the voice without starting it.
	};
	/// @name Globals
	/// @{
	/**
	 * @brief Sets global volume, applied on top of every voice's current gain
	 * @param gain Listener gain (0 = mute, 1 = unchanged)
	 */
	void setMasterGain(float gain);
	/**
	 * @brief Moves the listener pos in 3D space
	 * @param pos New position
	 */
	void setListenerPos(const Vec3f& pos);
	//pipeline
	/**
	 * @brief Opens the default audio device and makes a context current
	 * @return true on success, false if its already initialised or OpenAl failed
	 */
	bool init();
	/**
	 * @brief Frees every voice, sound and layer, then, closes the device
	 * @details Safe to call several times or on an uninitialised engine: it does nothing then.
	 */
	void shutdown();
	/**
	 * @brief Per-frame tick, called once per frame
	 *
	 * @details Advances active fades, drives branching, and releases voices that
	 * have finished playing (their VoiceId becomes invalid afterwards).
	 * Paused voices are left untouched.
	 *
	 * @param dt seconds elapsed since the previous call
	 */
	void update(float dt);
	/**
	 * @brief Description of last error
	 * @return string containing the failing call
	 */
	const std::string& lastError() const;
	//sonidos
	/**
	 * @brief Loads a WAV file from the assets folder
	 * @param filename path to a mono or stereo wav file (decoded to 16-bit PCM)
	 * @return Id of the new sound, return 0 on failure
	 */
	SoundId loadSoundFromFile(const std::string& filename);
	/**
	 * @brief Creates a sound from raw samples in memory
	 * @param samples Float samples ranging from [-1, 1] size = frames * channels
	 * @param frames Number of frames. 1 frame = one sample per channel
	 * @param channels 1 for mono, 2 for stereo
	 * @param sample_rate Samples per second -> usually 44100
	 * @return Id of the new sound, return 0 on failure
	 */
	SoundId createSound(const float* samples, std::size_t frames, int channels, int sample_rate);
	/**
	 * @brief Replaces the audio data of an existing sound, keeping its id
	 *
	 * @details Meant for regenerating a sound (for example, after editing its formula)
	 * without invalidating the SoundId held elsewhere
	 *
	 * @param sound Sound to overwrite
	 * @param samples Float samples ranging from [-1, 1] size = frames * channels
	 * @param frames Number of frames. 1 frame = one sample per channel
	 * @param channels 1 for mono, 2 for stereo
	 * @param sample_rate Samples per second -> usually 44100
	 * @return true on success, false otherwise (see lastError())
	 * @warning OpenAL cannot refill a buffer that is attached to a source,
	 * voices using this sound must be stopped first
	 */
	bool updateSound(SoundId sound, const float* samples, std::size_t frames, int channels, int sample_rate);
	/*
	por si me quiero complicar la vida
	using GeneratorFn = void(*)(float* out, std::size_t frames, void* userData);
	VoiceId playGenerator(GeneratorFn fn, void* userData, int channels, int sampleRate);
	*/
	/**
	 * @brief Frees a sound and stops every voice playing it
	 * @param id Sound to free, fails if unknown or already used by layering
	 */
	void unloadSound(SoundId id);
	/**
	 * @brief Length of a set sound at pitch 1.0f
	 * @param id Sound to get duration from
	 * @return Duration in secons or 0.0f if unknown
	 */
	float soundDuration(SoundId id) const;
	/// @}

	/// @name Voices
	/// @{

	/**
	 * @brief Starts playing a sound as a new voice
	 * @param id Sound to play
	 * @param params Initial gain, pitch, loop and paused state
	 * @return Id of the new voice
	 */
	VoiceId play(SoundId id, const PlayParams& params = {});
	/**
	 * @brief Stops a voice and frees it inmediately
	 * @param id Voice to stop, unknown IDs are ignored
	 */
	void stop(VoiceId id);
	/**
	 * @brief Pauses a voice, keeping its playback position
	 * @param id Voice to stop
	 */
	void pause(VoiceId id);
	/**
	 * @brief Resumes a paused voice or starts one creayed with PlayParams::startPaused
	 * @param id Voice to resume
	 */
	void resume(VoiceId id);
	/**
	 * @brief Changes the volume of a voice instantly
	 * @param id Voice to modify
	 * @param gain New gain, must be >= 0
	 */
	void setGain(VoiceId id, float gain);
	/**
	 * @brief Changes the playback speed of a voice (pitch)
	 * @param id Voice to modify
	 * @param pitch Speed multiplier, must be > 0
	 */
	void setPitch(VoiceId id, float pitch);
	/**
	 * @brief Enables or disables looping on a voice
	 * @param id Voice to modify
	 * @param loop true to loop forever, false to stop at the end
	 */
	void setLooping(VoiceId id, bool loop);
	/**
	 * @brief Places a voice in 3D space
	 * @param id  Voice to move
	 * @param pos New position
	 * @note OpenAL only spatialises mono sounds; stereo sounds ignore the position
	 */
	void setPosition(VoiceId id, const Vec3f& pos);
	/**
	 * @brief Whether a voice is currently audible (not paused, not finished)
	 * @param id Voice to ask
	 * @return true if the voice exists and its source is playing
	 */
	bool isPlaying(VoiceId id)const;
	/**
	 * @brief Whether a voice id still refers to a live voice (playing or paused)
	 * @param id Voice to check
	 * @return false once the voice has been stopped or reclaimed by update()
	 */
	bool isValid(VoiceId id)const;

	/// @}

	/// @name Effects
	/// @{
	/**
	 * @brief Moves a voice gain to a target value
	 * @param id Voice to Fade
	 * @param gain Target gain (>=0)
	 * @param duration Fade length in seconds
	 * @param stop_when_done Stop and free a voice when a fade ends
	 */
	void fadeTo(VoiceId id, float gain, float duration, bool stop_when_done = false);
	/**
	 * @brief Fades one voice out while the other fades in
	 * @param id_from Voice to fade out
	 * @param id_to Voice to fade in
	 * @param duration Crossfade length
	 * @param target_gain Final gain of id_to
	 */
	void crossFade(VoiceId id_from, VoiceId id_to, float duration, float target_gain = 1.0f);

	/// @}

	/// @name Layering
	/// Vertical layering: multiple synchronised loops that are faded in and out
	/// independently to change the sense of intensity of the music
	/// @{

	/**
	 * @brief Loads the layers and creates one paused, looping voice per layer
	 *
	 * @details All layers start muted
	 * All files must have the same length so the loops stay aligned
	 * @param paths WAV files, one per layer (at most kMaxLayers)
	 * @return false if layering is already initialised or a file fails to load (see lastError())
	 */
	bool initLayering(const std::vector<std::string>& paths);
	/**
	 * @brief Fades a layer in or out. The voice keeps looping so everything stays synced
	 * @param index Layer index, in [0, layerCount()]
	 * @param enabled true to make it audible, false to mute it
	 * @param fade_time Fade length in seconds
	 */
	void setLayerEnabled(std::size_t index, bool enabled, float fade_time = 0.4f);
	/**
	 * @brief Number of loaded layers
	 * @return 0 if initLayering() has not been called
	 */
	std::size_t layerCount() const;
	/**
	 * @brief Whether a layer is currently audible or not
	 * @param index Layer index
	 * @return false if index is out of range
	 */
	bool isLayerEnabled(std::size_t index) const;

	/**
	 * @brief Starts every layer at the same time so that they are aligned
	 * @return false if layering has not been initialised
	 */
	bool startLayering();
	/**
	 * @brief Stops every layer
	 */
	void stopLayering();
	/**
	 * @brief Whether the layering efect is currently playing
	 * @return true between startLayering() and stopLayering()
	 */
	bool isLayeringPlaying() const;

	static constexpr std::size_t kMaxLayers = 9; ///< Maximum number of layers accepted

	/// @}

	/// @name Branching
	/// Horizontal branching: music made of segments chained one after another.
	/// At the end of each segment the next one is chosen depending on the requested song
	/// @{


	/**
	 * @brief Descriprion of one branching segment, passed to initBranching();
	 */
	struct BranchSegmentDesc {
		std::string path;      ///< WAV file for the segment
		std::size_t next = 0;  ///< Index of the player played after this one
		std::size_t song = 0;  ///< Song this segment belongs to
	};

	/**
	 * @brief Loads all segments of the branching graph
	 * @param segments Segment list, the next fields index into the same vector
	 * @return false if a file fails to load or an index is out of range
	 */
	bool initBranching(const std::vector<BranchSegmentDesc>& segments);
	/**
	 * @brief Starts playing from the first segment of the requested song
	 * @return false if branching has not been initialised
	 */
	bool plaayBranching();
	/**
	 * @brief Stops branching playback and clears the queue
	 */
	void stopBranching();
	/**
	 * @brief Asks for the switch to another song
	 * @param song Song to switch to
	 */
	void requestSong(std::size_t song);

	/**
	 * @brief Segment currently playing
	 * @return Segment index or kNoSegment
	 */
	std::size_t currentSegment() const { return current_; }
	/**
	 * @brief Segment already queued
	 * @return Segment index or kNoSegment
	 */
	std::size_t queuedSegment() const { return queued_; }
	/**
	 * @brief Song requested with requestSong()
	 * @return Segment index or kNoSegment
	 */
	std::size_t requestedSegment() const { return requested_song_; }
	/**
	 * @brief Whether branching playback is running
	 * @return true between playBranching() and stopBranching()
	 */
	bool isBranchPlaying() const { return branching_playing_; }
	//getters for displaying branch times
	/**
	 * @brief Time left until the current segment ends (Used for UI)
	 * @return Seconds, or 0 if nothing is playing
	 */
	float branchTimeLeft() const;
	/**
	 * @brief Total length of a segmen
	 * @return Seconds, or 0 if nothing is playing
	 */
	float branchSegmentDuration() const;

	static constexpr std::size_t kNoSegment = static_cast<std::size_t>(-1); ///< sentinel value for branching

	/// @}

	/// @name Synth
	/// @{
	///
	/**
	 * @brief Waveform callback used by createSoundFromFunction()
	 * @param t Time in seconds since the start of the sound
	 * @param params User data passed through untouched
	 * @return Sample value in [-1, 1]
	 */
	using WaveFn = float(*)(float t, const void* params);
	/**
	 * @brief Builds a mono sound by sampling a mathematic function over time
	 * @param fn Function evaluated once per sample
	 * @param params User data forwarded to fn -> might be nullptr
	 * @param duration Length of sound in seconds
	 * @param sample_rate Samples per second
	 * @return Id of the new sound or 0 on failure
	 */
	SoundId createSoundFromFunction(WaveFn fn, const void* params, float duration, int sample_rate = 44100);

	/// @}

private:

	/**
	 * @brief State of an ongoing gain fade on a voice
	 */
	struct FadeState {
		bool active = false;        ///< A fade is in progress
		float from = 0.0f;          ///< Gain at the start of the fade
		float targetGain = 0.0f;    ///< Gain at the end of the fade
		float duration = 0.0f;      ///< Total fade length in seconds
		float elapsed = 0.0f;       ///< Seconds elapsed since the fade started
		bool stopWhenDone = false;  ///< Stop the voice when the fade ends
	};

	/**
	 * @brief Loaded audio data
	 */
	struct Sound {
		std::uint32_t buffer = 0; ///< OpenAL buffer name
		int channels = 0;         ///< 1 = mono, 2 = stereo
		float duration = 0.0f;    ///< Length in seconds
	};

	/**
	 * @brief A playing instance of a sound
	 */
	struct Voice {
		std::uint32_t source = 0;  ///< OpenAL source name
		SoundId sound = 0;         ///< Sound being played
		float gain = 0.0f;         ///< Current gain (kept in sync with the source)
		bool paused = false;       ///< Paused by the user; update() skips it
		FadeState fade;            ///< Active fade, if any
	};

	/**
	 * @brief One layer of the vertical layering system
	 */
	struct Layer {
		SoundId sound = 0;     ///< Loop played by this layer
		VoiceId voice = 0;     ///< Looping voice that plays it
		bool enabled = false;  ///< Audible (or fading in)
		float gain = 1.0f;     ///< Gain used when the layer is enabled
	};


	std::unordered_map<SoundId, Sound> sounds_; ///< Loaded sounds by id
	std::unordered_map<VoiceId, Voice> voices_; ///< Live voices by id

	std::vector<Layer> layers_; ///< Layering layers, in index order
	/**
	 * @brief Collects the OpenAL sources of every layer
	 * @return One source per layer, to start/stop them together (alSourcePlayv / alSourceStopv)
	 */
	std::vector<std::uint32_t> layerSources() const;

	bool layering_playing_ = false; ///< Layers are playing

	SoundId next_soundId_ = 1; ///< Next id to hand out (starts at 1, 0 is invalid)
	VoiceId next_voiceId_ = 1; ///< Next id to hand out (starts at 1, 0 is invalid)

	std::string lastError_; ///< Message returned by lastError()

	bool is_init_ = false;               ///< init() succeeded and shutdown() has not been called
	ALCdevice* snd_device_ = nullptr;    ///< OpenAL output device
	ALCcontext* snd_context_ = nullptr;  ///< OpenAL context made current on init()

	/**
	 * @brief Runtime data of one branching segment
	 */
	struct Branch {
		SoundId sound = 0;     ///< Audio of the segment
		std::size_t next = 0;  ///< Default next segment
		std::size_t song = 0;  ///< Song it belongs to
	};

	/**
	 * @brief Chooses the segment to play after the current one
	 * @return The current segment's @c next if the song has not changed,
	 * otherwise the first segment of the requested song
	 */
	std::size_t pickNextSegment() const;
	/**
	 * @brief Branching tick, called from update()
	 *
	 * @details Queues the next segment kQueueLookahead seconds before the current
	 * one ends and advances current_ when the queued segment starts
	 */
	void updateBranching();
	/**
	 * @brief Finds the entry segment of a song
	 * @param song Song index
	 * @return Index of its first segment, or kNoSegment if the song has none
	 */
	std::size_t firstBranchOfSong(std::size_t song) const;
	/**
	 * @brief OpenAL buffer of a segment
	 * @param index Segment index
	 * @return Buffer name, or 0 if the index is invalid
	 */
	std::uint32_t branchBuffer(std::size_t index) const;

	std::vector<Branch> branches_;            ///< All segments, indexed by BranchSegmentDesc order
	std::uint32_t branch_source_ = 0;         ///< Single OpenAL source where segments are queued
	std::size_t current_ = kNoSegment;        ///< Segment playing now
	std::size_t queued_ = kNoSegment;         ///< Segment queued after current_
	std::size_t requested_song_ = 0;          ///< Song asked for with requestSong()
	bool branching_playing_ = false;          ///< Branching playback is running
	static constexpr float kQueueLookahead = 0.2f; ///< Seconds before the end of a segment at which the next one is queued

};
}//snd