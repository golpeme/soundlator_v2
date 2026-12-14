#include "snd/preloaded_sound_funcs.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace snd::funcs {

	// ---------------------------------------------------------------------------
	// helpers
	// ---------------------------------------------------------------------------
	namespace {
		constexpr float kTwoPi = 6.28318530718f;

		//position inside the current period
		float phaseOf(float t, float freq) {
			const float cycles = t * freq;
			return cycles - std::floor(cycles);
		}

		//integer hash (PCG) -> [-1, 1]; same input, same output
		float hashToUnit(std::uint32_t n) {
			n = n * 747796405u + 2891336453u;
			n = ((n >> ((n >> 28u) + 4u)) ^ n) * 277803737u;
			n = (n >> 22u) ^ n;
			return static_cast<float>(n) / 4294967295.0f * 2.0f - 1.0f;
		}

		//white noise: a different random value for every sample
		float noiseAt(float t) {
			return hashToUnit(static_cast<std::uint32_t>(t * 44100.0f));
		}

		float hitAmp(char c) {
			if (c == 'x') return 1.0f;
			if (c == 'g') return 0.3f;   //ghost note
			return 0.0f;
		}

		std::size_t stepCount(const DrumBreak& p) {
			std::size_t n = std::strlen(p.ride);
			if (std::strlen(p.snare) < n) n = std::strlen(p.snare);
			if (std::strlen(p.kick) < n) n = std::strlen(p.kick);
			return n;
		}

		//dt = seconds since the hit, t = absolute time (for the noise)
		float snareVoice(float dt, float t) {
			const float body = std::exp(-dt / 0.06f)
				* (std::sin(kTwoPi * 180.0f * dt) + 0.5f * std::sin(kTwoPi * 330.0f * dt));
			const float rattle = noiseAt(t + 0.37f) * std::exp(-dt / 0.15f);
			return 0.5f * body + 0.6f * rattle;
		}

		float rideVoice(float dt, float t) {
			return 0.25f * noiseAt(t) * std::exp(-dt / 0.25f);
		}
	}

	// ---------------------------------------------------------------------------
	// basic waves
	// ---------------------------------------------------------------------------
	float sine(float t, const void* params) {
		const Tone& p = *static_cast<const Tone*>(params);
		return p.amp * std::sin(kTwoPi * p.freq * t);
	}

	float square(float t, const void* params) {
		const Tone& p = *static_cast<const Tone*>(params);
		return phaseOf(t, p.freq) < 0.5f ? p.amp : -p.amp;
	}

	float saw(float t, const void* params) {
		const Tone& p = *static_cast<const Tone*>(params);
		return p.amp * (2.0f * phaseOf(t, p.freq) - 1.0f);
	}

	float triangle(float t, const void* params) {
		const Tone& p = *static_cast<const Tone*>(params);
		return p.amp * (4.0f * std::fabs(phaseOf(t, p.freq) - 0.5f) - 1.0f);
	}

	// ---------------------------------------------------------------------------
	// drums
	// ---------------------------------------------------------------------------

	//phase = 2*pi * integral of f(t), with f(t) = f_end + (f_start - f_end) * e^(-t / tau)
	float kick(float t, const void* params) {
		const Kick& p = *static_cast<const Kick*>(params);
		const float phase = kTwoPi * (p.f_end * t
			+ (p.f_start - p.f_end) * p.tau_pitch * (1.0f - std::exp(-t / p.tau_pitch)));
		return p.amp * std::exp(-t / p.tau_amp) * std::sin(phase);
	}

	float drumBreakLength(const DrumBreak& p) {
		if (p.bpm <= 0.0f) return 0.0f;
		return 60.0f / (p.bpm * 4.0f) * static_cast<float>(stepCount(p));
	}

	//y(t) = sum of every hit still sounding: a_i * voice(t - t_i)
	float drumBreak(float t, const void* params) {
		const DrumBreak& p = *static_cast<const DrumBreak*>(params);
		const std::size_t steps = stepCount(p);
		if (steps == 0 || p.bpm <= 0.0f) return 0.0f;

		const float step = 60.0f / (p.bpm * 4.0f);   //one 16th note, in seconds
		const float loop = step * static_cast<float>(steps);
		if (p.lofi) t = std::floor(t * 26040.0f) / 26040.0f;   //sample & hold at the SP-1200 rate

		float out = 0.0f;
		for (std::size_t i = 0; i < steps; ++i) {
			const float a_ride = hitAmp(p.ride[i]);
			const float a_snare = hitAmp(p.snare[i]);
			const float a_kick = hitAmp(p.kick[i]);
			if (a_ride == 0.0f && a_snare == 0.0f && a_kick == 0.0f) continue;

			//t_i = step position + small "human" offset (fixed per step)
			const float t_i = static_cast<float>(i) * step
				+ hashToUnit(static_cast<std::uint32_t>(i)) * p.humanize_ms * 0.001f;
			float dt = t - t_i;
			if (dt < 0.0f) dt += loop;   //tails from the end of the loop continue at its start
			if (dt > 1.0f) continue;      //every voice has died out after 1 s

			out += a_ride * rideVoice(dt, t)
			     + a_snare * snareVoice(dt, t)
			     + a_kick * kick(dt, &p.kick_params);
		}

		out = std::tanh(0.8f * out);   //soft saturation, keeps it inside [-1, 1]
		if (p.lofi) out = std::round(out * 2048.0f) / 2048.0f;   //12 bit
		return out;
	}

	// ---------------------------------------------------------------------------
	// preloaded table: to add a sound, add its default params and one line here
	// ---------------------------------------------------------------------------
	namespace {
		const Tone kA440;
		const Tone kA220{ 220.0f, 0.5f };
		const Kick kKick;
		const DrumBreak kAmen;

		const Preloaded kPreloaded[] = {
			{ "Sine 440 Hz",     sine,      &kA440, 1.0f },
			{ "Square 220 Hz",   square,    &kA220, 1.0f },
			{ "Saw 220 Hz",      saw,       &kA220, 1.0f },
			{ "Triangle 440 Hz", triangle,  &kA440, 1.0f },
			{ "Kick",            kick,      &kKick, 0.6f },
			{ "Amen break",      drumBreak, &kAmen, drumBreakLength(kAmen) },
		};
	}

	std::size_t preloadedCount() {
		return sizeof(kPreloaded) / sizeof(kPreloaded[0]);
	}

	const Preloaded& preloaded(std::size_t i) {
		return kPreloaded[i];
	}

} // namespace snd::funcs
