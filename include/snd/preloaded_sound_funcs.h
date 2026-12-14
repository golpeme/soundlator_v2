
/**
 * @file preloaded_sound_funcs.h
 * @brief Preloaded sounds module of soundlator, ready-made wave functions for Audio::createSoundFromFunction()
 *
 *
 * @details
 * Every function has the Audio::WaveFn signature: it receives the time t in
 * seconds and a pointer to its parameter struct, and returns a sample in [-1, 1]:
 * **Tone**: parameters for the periodic oscillators (sine, square, saw, triangle)
 * **Kick**: parameters for a synthetic kick drum
 * **DrumBreak**: parameters for a full drum loop built from text patterns
 *
 * The UI lists the available sounds through a table of Preloaded entries
 * (name + function + default parameters + length), see preloadedCount() and preloaded()
 *
 * Use example:
 * @code
 * for (std::size_t i = 0; i < snd::funcs::preloadedCount(); ++i) {
 *     const snd::funcs::Preloaded& p = snd::funcs::preloaded(i);
 *     if (ImGui::Button(p.name)) {
 *         snd::Audio::SoundId id = audio.createSoundFromFunction(p.fn, p.params, p.duration);
 *         audio.play(id);
 *     }
 * }
 * @endcode
 *
 * @note To add a new sound: declare its parameter struct and function here, implement
 * it in the .cc and add one line to the table at the end of the .cc
 * Each function must receive the struct it expects through params, it is cast
 * without any check, passing nullptr or the wrong struct is undefined behaviour
 *
 * @author Manuel golpe <golpeme@esat-alumni.com>
 * @date 2026
 */
#pragma once

#include <cstddef>
#include "snd/audio.h"

namespace snd::funcs {

	// ---------------------------------------------------------------------------
	// parameters
	// ---------------------------------------------------------------------------

	/**
	 * @brief Parameters of a periodic oscillator, used by sine(), square(), saw() and triangle()
	 */
	struct Tone {
		float freq = 440.0f;   ///< Frequency in Hz (440 = A4)
		float amp = 0.5f;      ///< Peak amplitude [0, 1], the wave moves between -amp and amp
	};

	/**
	 * @brief Parameters of a synthetic kick drum, used by kick()
	 *
	 * @details The pitch falls exponentially from f_start to f_end while the volume
	 * decays exponentially to silence. Each tau is the time it takes the envelope
	 * to cover ~63% of its way (after 5 tau it is practically finished)
	 */
	struct Kick {
		float f_start = 150.0f;   ///< Frequency at the hit in Hz (the "click" of the attack)
		float f_end = 50.0f;      ///< Frequency the pitch falls towards in Hz (the "body")
		float tau_pitch = 0.03f;  ///< Time constant of the pitch drop in seconds
		float tau_amp = 0.25f;    ///< Time constant of the volume decay in seconds
		float amp = 0.9f;         ///< Peak amplitude at the hit [0, 1]
	};

	/**
	 * @brief Parameters of a drum loop, used by drumBreak()
	 *
	 * @details Each instrument is a text pattern with one char per 16th note:
	 * 'x' is a hit, 'g' a ghost note (same hit, much quieter) and '.' a rest.
	 * The default patterns have 32 steps, two bars of 4/4
	 */
	struct DrumBreak {
		float bpm = 136.0f;                                    ///< Tempo in beats per minute, one 16th note lasts 60 / bpm / 4 seconds
		const char* ride = "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x."; ///< Ride cymbal pattern
		const char* snare = "....x..g.g..x..g....x..g.g..x..g"; ///< Snare pattern, accepts ghost notes
		const char* kick = "x.x.......xx....x.x.......xx...."; ///< Kick drum pattern
		float humanize_ms = 4.0f;   ///< Max random timing offset per hit in ms, 0 = perfectly on the grid
		bool lofi = true;           ///< 12 bit + 26 kHz sample & hold, like an SP-1200
		Kick kick_params;           ///< Sound of each kick hit
	};

	// ---------------------------------------------------------------------------
	// wave functions (Audio::WaveFn)
	// ---------------------------------------------------------------------------

	/**
	 * @brief Sine wave, the purest tone (only the fundamental frequency)
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a Tone
	 * @return amp * sin(2 * pi * freq * t)
	 */
	float sine(float t, const void* params);
	/**
	 * @brief Square wave: jumps between amp and -amp every half period
	 * @details Only odd harmonics, sounds hollow, like old consoles
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a Tone
	 * @return amp during the first half of each period, -amp during the second one
	 */
	float square(float t, const void* params);
	/**
	 * @brief Sawtooth wave: rises linearly from -amp to amp, then drops instantly
	 * @details Contains every harmonic, sounds bright and buzzy
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a Tone
	 * @return Sample value in [-amp, amp]
	 */
	float saw(float t, const void* params);
	/**
	 * @brief Triangle wave: rises and falls linearly between -amp and amp
	 * @details Only odd harmonics but much weaker than the square, sounds soft, close to a sine
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a Tone
	 * @return Sample value in [-amp, amp]
	 */
	float triangle(float t, const void* params);
	/**
	 * @brief Kick drum: sine with an exponential pitch drop and an exponential volume decay
	 *
	 * @details
	 * freq(t) = f_end + (f_start - f_end) * e^(-t / tau_pitch)
	 * amp(t)  = amp * e^(-t / tau_amp)
	 *
	 * The phase is the integral of freq(t), not freq(t) * t, otherwise the pitch
	 * sweep would sound wrong:
	 * phase(t) = 2 * pi * (f_end * t + (f_start - f_end) * tau_pitch * (1 - e^(-t / tau_pitch)))
	 *
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a Kick
	 * @return amp(t) * sin(phase(t))
	 */
	float kick(float t, const void* params);
	/**
	 * @brief Drum loop: mixes ride, snare and kick following the patterns of a DrumBreak
	 *
	 * @details The loop repeats every drumBreakLength() seconds. Each hit is
	 * shifted by up to humanize_ms so it does not sound robotic, and if lofi
	 * is enabled the result is downsampled and quantised to 12 bits
	 *
	 * @param t Time in seconds since the start of the sound
	 * @param params Pointer to a DrumBreak
	 * @return Sample value in [-1, 1]
	 */
	float drumBreak(float t, const void* params);

	/**
	 * @brief Length of one loop of the pattern
	 * @param p Drum loop to measure
	 * @return Seconds: number of steps * 60 / bpm / 4
	 */
	float drumBreakLength(const DrumBreak& p);

	// ---------------------------------------------------------------------------
	// table of preloaded sounds (default parameters), for the UI
	// ---------------------------------------------------------------------------

	/**
	 * @brief One ready to generate sound: function + default parameters + length
	 */
	struct Preloaded {
		const char* name;     ///< Name shown in the UI
		Audio::WaveFn fn;     ///< Wave function that generates the sound
		const void* params;   ///< Default parameters, points to the struct fn expects
		float duration;       ///< Length of the generated sound in seconds
	};

	/**
	 * @brief Number of entries in the preloaded table
	 * @return Entry count, valid indices are [0, preloadedCount())
	 */
	std::size_t preloadedCount();

	/**
	 * @brief Entry of the preloaded table
	 * @param i Entry index, must be < preloadedCount()
	 * @return Reference to the entry, it lives for the whole program
	 */
	const Preloaded& preloaded(std::size_t i);

} // namespace snd::funcs