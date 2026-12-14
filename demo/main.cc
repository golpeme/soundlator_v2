/**
 * @file main.cc
 * @brief Entry point of soundlator, a technical demo of crossfading, layering and branching
 *
 *
 * @details
 * Initialises the audio engine (snd::Audio) and the window (app::Window), loads the
 * demo assets and runs the main loop. The UI is split in two ImGui panels:
 * **soundlator**: global settings, loaded sounds, active voices, synth and preloaded sounds
 * **Music**: the adaptive music techniques (branching, layering and crossfade)
 *
 * The UI keeps its own lists of sounds and voices (SoundEntry, VoiceEntry) to display
 * names and slider values; voices that the engine has already freed are removed
 * from the list every frame using snd::Audio::isValid()
 *
 * @note Asset paths are relative to the working directory, run the executable from
 * the project root so the assets folder can be found
 *
 * @author Manuel golpe <golpeme@esat-alumni.com>
 * @date 2026
 */
#include <imgui.h>
#include <implot.h>

#include "app/window.h"
#include "snd/audio.h"
#include "snd/synth.h"
#include "snd/preloaded_sound_funcs.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

static const int kWindowWidth = 1240; ///< Initial window width in pixels
static const int kWindowHeight = 720; ///< Initial window height in pixels

/// Wave functions selectable in the Synth section, same order as kWaveNames
static const snd::Audio::WaveFn kWaves[] = { snd::synth::sine, snd::synth::square,
											 snd::synth::saw, snd::synth::triangle };
/// Names shown in the Synth wave combo, same order as kWaves
static const char* kWaveNames[] = { "Sine", "Square", "Saw", "Triangle" };

/**
 * @brief UI entry of a sound: where it comes from and its id in the engine
 */
struct SoundEntry {
	std::string path;            ///< File path, or "synth: ..." for generated sounds
	snd::Audio::SoundId id = 0;  ///< Engine id, 0 if not loaded
};

/**
 * @brief UI entry of an active voice: its id plus the values shown in the sliders
 *
 * @details The engine does not expose getters for gain, pitch, loop or position,
 * so the UI keeps its own copy and sends it to the engine when a slider changes
 */
struct VoiceEntry {
	snd::Audio::VoiceId id = 0;  ///< Engine id of the voice
	std::string name;            ///< Name of the sound it plays
	float gain = 1.0f;           ///< Current gain
	float pitch = 1.0f;          ///< Current pitch
	bool loop = false;           ///< Looping enabled
	float posX = 0.0f;           ///< X position in 3D space
	float posY = 0.0f;           ///< Y position in 3D space
	float posZ = 0.0f;           ///< Z position in 3D space
	float fadeTarget = 0.0f;     ///< Target gain for the Fade button
	float fadeTime = 2.0f;       ///< Fade length in seconds
};

/**
 * @brief Combo box to pick one of the active voices, used by the crossfade section
 *
 * @details If the selected voice no longer exists the selection is reset to 0
 * and "-" is displayed
 *
 * @param label Text shown next to the combo, must be unique in the window
 * @param selected Selected voice id, updated when the user picks another one
 * @param voices Active voices to list
 */
static void voiceCombo(const char* label,
	snd::Audio::VoiceId& selected,
	const std::vector<VoiceEntry>& voices) {

	const VoiceEntry* current = nullptr;
	for (const VoiceEntry& voice : voices)
		if (voice.id == selected) current = &voice;
	if (!current) selected = 0;

	std::string preview = current
		? std::to_string(current->id) + " - " + current->name : "-";

	if (ImGui::BeginCombo(label, preview.c_str())) {
		for (const VoiceEntry& voice : voices) {
			std::string item = std::to_string(voice.id) + " - " + voice.name;
			if (ImGui::Selectable(item.c_str(), voice.id == selected))
				selected = voice.id;
		}
		ImGui::EndCombo();
	}
}

/**
 * @brief Draws the main panel: globals, play params, sounds, voices, synth, preloaded sounds and last error
 * @param audio Audio engine
 * @param sounds Sound list, new generated sounds are appended to it
 * @param voices Active voice list, new voices are appended to it
 * @param params Play params used when pressing Play on a sound
 * @param masterGain Master gain slider value
 * @param listenerX Listener X position slider value
 */
static void DrawAudioPanel(snd::Audio& audio,
	std::vector<SoundEntry>& sounds,
	std::vector<VoiceEntry>& voices,
	snd::Audio::PlayParams& params,
	float& masterGain, float& listenerX) {

	ImGui::SetNextWindowSize(ImVec2(560, 720), ImGuiCond_FirstUseEver);
	ImGui::Begin("soundlator");

	ImGui::Text("%.1f FPS | %d voices", ImGui::GetIO().Framerate, static_cast<int>(voices.size()));

	//global
	if (ImGui::CollapsingHeader("Global", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::SliderFloat("Master gain", &masterGain, 0.0f, 2.0f))
			audio.setMasterGain(masterGain);
		if (ImGui::SliderFloat("Listener X", &listenerX, -10.0f, 10.0f))
			audio.setListenerPos({ listenerX, 0.0f, 0.0f });
	}

	//play params
	if (ImGui::CollapsingHeader("Play params", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::SliderFloat("Gain##play", &params.gain, 0.0f, 2.0f);
		ImGui::SliderFloat("Pitch##play", &params.pitch, 0.1f, 3.0f);
		ImGui::Checkbox("Loop##play", &params.loop);
		ImGui::SameLine();
		ImGui::Checkbox("Start paused##play", &params.startPaused);
	}

	//sounds
	if (ImGui::CollapsingHeader("Sounds", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (int i = 0; i < static_cast<int>(sounds.size()); ++i) {
			SoundEntry& sound = sounds[i];
			ImGui::PushID(i);

			if (sound.id != 0) {
				ImGui::Text("[%u] %s (%.2f s)", sound.id, sound.path.c_str(), audio.soundDuration(sound.id));

				if (ImGui::Button("Play")) {
					snd::Audio::VoiceId voiceId = audio.play(sound.id, params);
					if (voiceId != 0) {
						VoiceEntry entry;
						entry.id = voiceId;
						entry.name = sound.path;
						entry.gain = params.gain;
						entry.pitch = params.pitch;
						entry.loop = params.loop;
						voices.push_back(entry);
					}
				}
				ImGui::SameLine();
				if (ImGui::Button("Unload")) {
					audio.unloadSound(sound.id);
					sound.id = 0;
				}
			}
			else {
				ImGui::TextDisabled("%s (not loaded)", sound.path.c_str());
				ImGui::SameLine();
				if (ImGui::Button("Load")) {
					sound.id = audio.loadSoundFromFile(sound.path);
				}
			}

			ImGui::PopID();
		}
	}

	//active voices
	if (ImGui::CollapsingHeader("Voices", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (voices.empty())
			ImGui::TextDisabled("No active voices");

		for (VoiceEntry& voice : voices) {
			ImGui::PushID(static_cast<int>(voice.id));
			ImGui::Separator();
			ImGui::Text("Voice %u - %s - %s", voice.id, voice.name.c_str(),
				audio.isPlaying(voice.id) ? "playing" : "paused");

			if (ImGui::Button("Pause")) audio.pause(voice.id);
			ImGui::SameLine();
			if (ImGui::Button("Resume")) audio.resume(voice.id);
			ImGui::SameLine();
			if (ImGui::Button("Stop")) audio.stop(voice.id);   //removed from the list on the next frame

			if (ImGui::SliderFloat("Gain", &voice.gain, 0.0f, 2.0f))
				audio.setGain(voice.id, voice.gain);
			if (ImGui::SliderFloat("Pitch", &voice.pitch, 0.1f, 3.0f))
				audio.setPitch(voice.id, voice.pitch);
			if (ImGui::Checkbox("Loop", &voice.loop))
				audio.setLooping(voice.id, voice.loop);
			ImGui::SliderFloat("Position X", &voice.posX, -10.0f, 10.0f);
			ImGui::SliderFloat("Position Y", &voice.posY, -10.0f, 10.0f);
			ImGui::SliderFloat("Position Z", &voice.posZ, -10.0f, 10.0f);
			audio.setPosition(voice.id, { voice.posX, voice.posY, voice.posZ });

			ImGui::SliderFloat("Fade target", &voice.fadeTarget, 0.0f, 2.0f);
			ImGui::SliderFloat("Fade time (s)", &voice.fadeTime, 0.0f, 5.0f);
			if (ImGui::Button("Fade"))
				audio.fadeTo(voice.id, voice.fadeTarget, voice.fadeTime);
			ImGui::SameLine();
			if (ImGui::Button("Fade out + stop"))
				audio.fadeTo(voice.id, 0.0f, voice.fadeTime, true);

			ImGui::PopID();
		}
	}

	//synth
	if (ImGui::CollapsingHeader("Synth", ImGuiTreeNodeFlags_DefaultOpen)) {
		static int wave = 0;
		static snd::synth::Tone tone;
		static snd::synth::Kick kick;
		static float duration = 1.0f;

		ImGui::Combo("Wave", &wave, kWaveNames, 4);
		ImGui::SliderFloat("Freq (Hz)", &tone.freq, 20.0f, 2000.0f);
		ImGui::SliderFloat("Amp", &tone.amp, 0.0f, 1.0f);
		ImGui::SliderFloat("Duration (s)##synth", &duration, 0.1f, 5.0f);

		if (ImGui::Button("Generate wave")) {
			SoundEntry entry;
			entry.path = std::string("synth: ") + kWaveNames[wave] + " " + std::to_string((int)tone.freq) + " Hz";
			entry.id = audio.createSoundFromFunction(kWaves[wave], &tone, duration);
			if (entry.id != 0) sounds.push_back(entry);
		}
		ImGui::SameLine();
		if (ImGui::Button("Generate kick")) {
			SoundEntry entry;
			entry.path = "synth: kick";
			entry.id = audio.createSoundFromFunction(snd::synth::kick, &kick, 0.6f);
			if (entry.id != 0) sounds.push_back(entry);
		}
	}

	//preloaded sounds, three buttons per row
	if (ImGui::CollapsingHeader("Preloaded sounds", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (std::size_t i = 0; i < snd::funcs::preloadedCount(); ++i) {
			const snd::funcs::Preloaded& preloaded = snd::funcs::preloaded(i);
			if (i % 3 != 0) ImGui::SameLine();
			if (ImGui::Button(preloaded.name)) {
				SoundEntry entry;
				entry.path = std::string("synth: ") + preloaded.name;
				entry.id = audio.createSoundFromFunction(preloaded.fn, preloaded.params, preloaded.duration);
				if (entry.id != 0) sounds.push_back(entry);
			}
		}
	}

	//errors
	ImGui::Separator();
	const std::string& err = audio.lastError();
	ImGui::TextWrapped("Last error: %s", err.empty() ? "-" : err.c_str());

	ImGui::End();
}

/**
 * @brief Draws the music panel: branching, layering and crossfade controls
 * @param audio Audio engine
 * @param voices Active voices, listed in the crossfade combos
 */
static void DrawMusicPanel(snd::Audio& audio, const std::vector<VoiceEntry>& voices) {

	ImGui::SetNextWindowPos(ImVec2(570, 10), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(500, 700), ImGuiCond_FirstUseEver);
	ImGui::Begin("Music");

	//branching
	if (ImGui::CollapsingHeader("Branching", ImGuiTreeNodeFlags_DefaultOpen)) {
		//must match the songs and segment order passed to initBranching() in main()
		static const char* kSongs[] = { "Title", "World 1", "World 2", "World 3" };
		static const char* kSegments[] = { "title_loop", "world1_intro", "world1_loop",
			"world2_intro", "world2_loop", "world3_intro", "world3_loop" };

		if (!audio.isBranchPlaying()) {
			if (ImGui::Button("Play branching")) audio.plaayBranching();
		}
		else {
			if (ImGui::Button("Stop branching")) audio.stopBranching();
		}

		for (std::size_t i = 0; i < 4; ++i) {
			if (i > 0) ImGui::SameLine();
			if (ImGui::Button(kSongs[i])) audio.requestSong(i);
		}

		const std::size_t current = audio.currentSegment();
		const std::size_t queued = audio.queuedSegment();
		ImGui::Text("Requested: %s", kSongs[audio.requestedSegment()]);
		ImGui::Text("Playing: %s", current == snd::Audio::kNoSegment ? "-" : kSegments[current]);
		ImGui::Text("Queued: %s", queued == snd::Audio::kNoSegment ? "-" : kSegments[queued]);

		const float left = audio.branchTimeLeft();
		const float total = audio.branchSegmentDuration();
		ImGui::Text("Time left: %.1f / %.1f s", left, total);
		ImGui::ProgressBar(total > 0.0f ? 1.0f - left / total : 0.0f, ImVec2(-1.0f, 0.0f));
	}

	//layering
	if (ImGui::CollapsingHeader("Layering", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (std::size_t i = 0; i < audio.layerCount(); ++i) {
			bool enabled = audio.isLayerEnabled(i);
			if (ImGui::Checkbox(("Layer " + std::to_string(i + 1)).c_str(), &enabled))
				audio.setLayerEnabled(i, enabled);
		}
	}

	//crossfade between two active voices
	if (ImGui::CollapsingHeader("Crossfade", ImGuiTreeNodeFlags_DefaultOpen)) {
		static snd::Audio::VoiceId fromId = 0;
		static snd::Audio::VoiceId toId = 0;
		static float duration = 2.0f;
		static float targetGain = 1.0f;

		voiceCombo("From voice", fromId, voices);
		voiceCombo("To voice", toId, voices);
		ImGui::SliderFloat("Duration (s)", &duration, 0.1f, 10.0f);
		ImGui::SliderFloat("Target gain", &targetGain, 0.0f, 2.0f);

		if (ImGui::Button("Start fade") && fromId != 0 && toId != 0)
			audio.crossFade(fromId, toId, duration, targetGain);
	}

	ImGui::End();
}


/**
 * @brief Entry point: initialises audio and window, loads the demo assets and runs the main loop
 *
 * @details Each frame: computes dt, updates the audio engine, removes the voices it has
 * freed from the UI list and draws both panels. Layering and branching failures are only
 * logged, so the rest of the demo keeps working if their assets are missing
 *
 * @return 0 on normal exit, 1 if the audio engine or the window failed to initialise
 */
int main(int, char**)
{
	snd::Audio audio;
	if (!audio.init()) {
		std::cerr << "init: " << audio.lastError() << std::endl;
		return 1;
	}

	app::Window window;
	if (!window.init(kWindowWidth, kWindowHeight, "soundlator")) {
		std::cerr << "window init failed" << std::endl;
		audio.shutdown();
		return 1;
	}


	std::vector<SoundEntry> sounds = {
		{ "assets/mono/pepe_mono.wav" },
		{ "assets/stereo/pepe_stereo.wav" },
		{ "assets/mono/dnb_170bpm_mono.wav" },
		{ "assets/stereo/not_a_tuna_stereo.wav"},
	};

	for (SoundEntry& sound : sounds) {
		sound.id = audio.loadSoundFromFile(sound.path);
		if (sound.id == 0)
			std::cerr << "load " << sound.path << ": " << audio.lastError() << std::endl;
	}

	std::vector<std::string> layering = {
		"assets/layering/sixty/onetwenty/1.wav",
		"assets/layering/sixty/onetwenty/2.wav",
		"assets/layering/sixty/onetwenty/3.wav",
		"assets/layering/sixty/onetwenty/4.wav",
		"assets/layering/sixty/onetwenty/5.wav",
		"assets/layering/sixty/onetwenty/6.wav",
		"assets/layering/sixty/onetwenty/7.wav",
		"assets/layering/sixty/onetwenty/8.wav",
		"assets/layering/sixty/onetwenty/9.wav"
	};

	if (!audio.initLayering(layering)) {
		std::cerr << "layering: " << audio.lastError() << std::endl;
	}

	//{ path, next segment, song }: each intro goes to its loop and each loop repeats itself
	if (!audio.initBranching({ { "assets/branching/title_loop.wav",   0, 0 },
							{ "assets/branching/world_1_intro.wav", 2, 1 },
							{ "assets/branching/world_1_loop.wav",  2, 1 },
							{ "assets/branching/world_2_intro.wav", 4, 2 },
							{ "assets/branching/world_2_loop.wav",  4, 2 },
							{ "assets/branching/world_3_intro.wav", 6, 3 },
							{ "assets/branching/world_3_loop.wav",  6, 3 } })) {
		std::cerr << "branching: " << audio.lastError() << std::endl;
	}

	std::vector<VoiceEntry> voices;
	snd::Audio::PlayParams params;
	float masterGain = 1.0f;
	float listenerX = 0.0f;

	double last_time = window.time();   //seconds

	while (window.isOpen()) {
		const double current_time = window.time();
		const float dt = static_cast<float>(current_time - last_time);
		last_time = current_time;

		audio.update(dt);

		//drop the voices the engine has already freed
		for (auto it = voices.begin(); it != voices.end();) {
			if (!audio.isValid(it->id)) it = voices.erase(it);
			else it++;
		}
		window.beginFrame();
		DrawAudioPanel(audio, sounds, voices, params, masterGain, listenerX);
		DrawMusicPanel(audio, voices);
		window.endFrame();
	}
	audio.shutdown();
	window.shutdown();
	return 0;
}