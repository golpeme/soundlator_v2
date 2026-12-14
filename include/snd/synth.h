/**
 * @file synth.h
 * @brief Synth module for soundlator, a set of basic waveforms built from mathematic functions
 *
 * @details Every funcion matches snd::Audio::WaveFn, so they can be passed straight to
 * snd::Audio::createSoundFromFunction() together with their parameter struct:
 * **Tone**: parameters for the pericodic oscillators (sine, square, saw, triangle)
 * **Kick**: parameters for a synthetised kick drum (sine with pitch and volume envelopes)
 *
 * @note Each function must receive the struct it expects through params, it is cast
 * without any check. Passing nullptr or the wrong struct is undefined behaviour
 *
 * @author
 * @date
 */
#pragma once
namespace snd::synth {

	/**
	 * @brief Parameters of a periodic oscilator, used by sine(), square(), saw() and triangle()
	 */
	struct Tone {
		float freq = 440.0f; ///< default requency in Hz
		float amp = 0.5f;    ///< default peak amplitude, the wave moves between -amp and amp
	};

	/**
	 * @brief Parameters of a synthetised kick drum, used only by kick()
	 *
	 * @details The pitch falls exponentially from f_start to f_end while the volume
	 * decays exponentially to silence.
	 *
	 */
	struct Kick {
		float f_start = 150.0f;  ///< Frequency at t = 0 in Hz (the "click" of the attack)
		float f_end = 50.0f;     ///< Frequency the pitch falls towards in Hz (the "body")
		float tau_pitch = 0.03f; ///< Time constant of the pitch drop in seconds
		float tau_amp = 0.25f;   ///< Time constant of the volume decay in seconds
		float amp = 0.9f;        ///< Peak amplitude at t = 0 [0, 1]
	};

	/**
	 * @brief Sine wave
	 * @param t Time in seconsds since last start of the sound
	 * @param params Pointer to a Tone
	 * @return amp * sinf(2 * pi * freq * t)
	 */
	float sine(float t, const void* params);
	/**
	 * @brief Square wave: jumps between amp and -amp every half period
	 * @param t Time in seconsds since last start of the sound
	 * @param params Pointer to a Tone
	 * @return amp during the first half of each period, -amp during the second one
	 */
	float square(float t, const void* params);
	/**
	 * @brief Sawtooth wave, rises linearly from -amp to amp, then drops instantly
	 * @param t Time in seconsds since last start of the sound
	 * @param params Pointer to a Tone
	 * @return Sample value in [-amp, amp]
	 */
	float saw(float t, const void* params);
	/**
	 * @brief Triangle wave, rises and falls linearly between -amp and amp
	 * @param t Time in seconsds since last start of the sound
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
	 * @param t Time in seconsds since last start of the sound
	 * @param params Pointer to a Tone
	 * @return amp(t) * sinf(phase(t))
	 */
	float kick(float t, const void* params);
}
