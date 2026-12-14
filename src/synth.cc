#include "snd/synth.h"
#include <cmath>

namespace snd::synth {
	namespace {
		constexpr float kTwoPi = 6.28318530718f;
		//position inside the current period, in [0, 1)
		float phaseOf(float t, float freq) {
			const float cycles = t * freq;
			return cycles - std::floor(cycles);
		}
	}

	float sine(float t, const void* params) {
		const Tone& p = *static_cast<const Tone*>(params);
		return p.amp * std::sinf(kTwoPi * p.freq * t);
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

	//phase = 2PI S f(t) dt, with f(t) = f_end + (f_start - f_end)·e^(-t/tau)
	float kick(float t, const void* params) {
		const Kick& p = *static_cast<const Kick*>(params);
		const float phase = kTwoPi * (p.f_end * t
			+ (p.f_start - p.f_end) * p.tau_pitch * (1.0f - std::exp(-t / p.tau_pitch)));
		return p.amp * std::exp(-t / p.tau_amp) * std::sinf(phase);
	}
}