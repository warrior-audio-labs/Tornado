#include "plugin.hpp"
#include "TornadoFx.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

// Tornado Filter Unit (Warrior Audio Labs): accessible dual morphing
// multimode filter instrument with a 16-program FX section, dual ADSRs,
// per-filter LFOs/envelope followers, a 64-step filter sequencer and six
// assignable CVs. Original implementation modelled on the published
// Moonwind MkII architecture; no JoMoX code, text or artwork is used.
// Param/input/output enum order = panel creation (tab) order.
//
// Builder constants (documented, tunable by ear):
//  - Audio path works in volts/5 (so +/-1 is +/-5 V). Input trim x0.2,
//    output x5 nominal, then VCA and master volume; every output is
//    sanitised and clamped to +/-10 V.
//  - Effective cutoff per filter (log2/octave sum, clamped 10 Hz to
//    20 kHz and to sr*0.45):
//      base (knob, or sequencer step value while the sequencer runs)
//      + Filter CV input (1 V/oct when patched)
//      + MIDI pitch tracking ((note-60)/12 octaves while a note is held)
//      + filter envelope x amount(L/R) x 4 octaves
//      + LFO x amount x 2 octaves
//      + envelope follower x amount x 2 octaves
//      + assignable CV destinations to cutoff (x2 octaves full-scale)
//  - Q: effective qFb = effQ x 1.1. Resonance: resFb = effRes x 4.2.
//    Total feedback clamped to 4.25 (four-pole cascade, so the loop
//    reaches -180 degrees at cutoff and self-oscillates at the top of
//    Resonance travel); per-stage tanh bounds every state, keeping the
//    oscillation finite. Q at maximum with Resonance 0 stays
//    narrow-band only (qFb alone, 1.1, is far below the oscillation
//    threshold).
//  - Envelope/gate: envelopes are one-pole exponential ADSRs reaching
//    ~98% of target in the spoken segment time (coeff exp(-4/(T*sr))).
//    Gate threshold 1 V; MIDI held notes gate when the Gate jack is
//    unplugged; a gate edge also resets both LFO phases (manual basics).
//    MIDI velocity scales the VCA envelope (0.15 + 0.85*vel) only when
//    the gate comes from MIDI. Sustain pedal CC64 is ignored by design.
//  - Envelope followers: one-pole level detectors, tau ~10 ms, on each
//    filter's own (post-routing) input signal.
//  - LFO waveforms: 64 generated shapes = 8 families (sine, triangle,
//    saw up, saw down, square, offset square, random, slew random) x
//    8 phase/duty variants, spoken by name. Rates 0.02 Hz..1 kHz log.
//  - CV outputs: log2(effHz/261.625565) volts (0 V = C4), clamped
//    +/-10 V, following sequencer/envelope/LFO exactly as heard.
//  - VCA CV jack: unplugged = VCA envelope control; plugged = CV only,
//    clamp(cv/5) x VCA Gain knob (0 V closed, +5 V open, Rack-scaled).
//  - Assignable CV scalings (contrib = clamp(cv/5,-2,2) x amount):
//    cutoff x2 octaves; Q/resonance/LFO-amount/FX params/FX feedback/
//    noise +-1.0 full-scale; shape +-3 steps; LFO rate x2 octaves;
//    LFO waveform +-12 shapes; FX algorithm +-15 steps; metallic noise
//    and cutoff slide clamp01 (slide tau up to 0.25 s on the cutoff).
//  - Sequencer divisions: whole/half/quarter/eighth/16th/32nd notes
//    against the BPM; an external clock is treated as 16th-note pulses
//    (pulses per step 16/8/4/2/1/1 — a 32nd step needs 32nd pulses).
//    Steps per bar = min(32, length). Record snapshots the fully
//    effective cutoff/Q/resonance of the outgoing step at each step
//    boundary (knob base + all CV/LFO/envelope sums); Undo (one level)
//    restores the pattern store captured when Record was armed.
//  - Topology is a gain/connection matrix between the two filter cores,
//    the FX output (one-sample-delayed FX feedback, clamped x0.9) and
//    the output mix. Noise is white (mono) plus a high-passed metallic
//    component when assigned. No touchpad behaviour anywhere.

static float tSan(float v) { return std::isfinite(v) ? v : 0.f; }
static float tClampiF(float v, float lo, float hi) { v = tSan(v); return v < lo ? lo : (v > hi ? hi : v); }
static float tClampf(float v, float lo, float hi) { v = tSan(v); return v < lo ? lo : (v > hi ? hi : v); }
static float tClamp01(float v) { return tClampf(v, 0.f, 1.f); }
static int tClampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float tParseFloat(const std::string& s, bool* ok) {
	const char* c = s.c_str();
	while (*c && !((*c >= '0' && *c <= '9') || *c == '-' || *c == '+')) c++;
	if (!*c) { if (ok) *ok = false; return 0.f; }
	char* end = nullptr;
	float v = std::strtof(c, &end);
	if (ok) *ok = end != c && std::isfinite(v);
	return v;
}
static float tHzFromFrac(float frac, float lo, float hi) {
	return lo * std::pow(hi / lo, tClamp01(frac));
}
static float tFracFromHz(float hz, float lo, float hi) {
	hz = tClampf(hz, lo, hi);
	return tClamp01(std::log(hz / lo) / std::log(hi / lo));
}

static const float kDivisionBeats[6] = {4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f};
static const int kClockPulsesPerStep[6] = {16, 8, 4, 2, 1, 1};
// 64 LFO shape names: 8 families x 8 phase/duty variants (generated).
static std::vector<std::string>& tornadoLfoNames() {
	static std::vector<std::string> names;
	if (names.empty()) {
		static const char* fams[8] = {"Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Offset Square", "Random", "Slew Random"};
		static const char* vars[8] = {"", " Phase 2", " Phase 3", " Phase 4", " Phase 5", " Phase 6", " Phase 7", " Phase 8"};
		for (int v = 0; v < 8; v++) {
			for (int f = 0; f < 8; f++) {
				std::string n = fams[f];
				if (v > 0) n += vars[v];
				names.push_back(n);
			}
		}
	}
	return names;
}

struct Tornado : Module {
	enum ParamId {
		TOPOLOGY_PARAM, INPUT_ROUTING_PARAM, NOISE_LEVEL_PARAM,
		F1_SHAPE_PARAM, F1_CUTOFF_PARAM, F1_Q_PARAM, F1_RES_PARAM,
		F1_LFO_RATE_PARAM, F1_LFO_WAVE_PARAM, F1_LFO_AMT_PARAM, F1_ENVFOL_AMT_PARAM,
		F2_SHAPE_PARAM, F2_CUTOFF_PARAM, F2_Q_PARAM, F2_RES_PARAM,
		F2_LFO_RATE_PARAM, F2_LFO_WAVE_PARAM, F2_LFO_AMT_PARAM, F2_ENVFOL_AMT_PARAM,
		FIL_ENV_A_PARAM, FIL_ENV_D_PARAM, FIL_ENV_S_PARAM, FIL_ENV_R_PARAM,
		FIL_ENV_AMT_L_PARAM, FIL_ENV_AMT_R_PARAM,
		VCA_ENV_A_PARAM, VCA_ENV_D_PARAM, VCA_ENV_S_PARAM, VCA_ENV_R_PARAM,
		VCA_GAIN_PARAM,
		FX_ALGORITHM_PARAM, FX_PARAM1_PARAM, FX_PARAM2_PARAM, FX_PARAM3_PARAM, FX_FEEDBACK_PARAM,
		SEQ_RUN_PARAM, SEQ_RESET_PARAM, SEQ_BPM_PARAM, SEQ_DIVISION_PARAM, SEQ_LENGTH_PARAM,
		SEQ_RECORD_PARAM, SEQ_UNDO_PARAM,
		STEP_SELECT_PARAM,
		STEP_F1_CUTOFF_PARAM, STEP_F1_Q_PARAM, STEP_F1_RES_PARAM,
		STEP_F2_CUTOFF_PARAM, STEP_F2_Q_PARAM, STEP_F2_RES_PARAM,
		CV_SELECT_PARAM, CV_DEST_PARAM, CV_AMOUNT_PARAM,
		MASTER_VOLUME_PARAM,
		// Appended after the frozen list (append-only per Control Spec):
		// read-only speakable transport status for blind sequencing.
		STATUS_PARAM,
		BYPASS_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_LEFT, IN_RIGHT, IN_F1_CV, IN_F2_CV, IN_GATE, IN_VCA_CV, IN_CLOCK,
		IN_CV1, IN_CV2, IN_CV3, IN_CV4, IN_CV5, IN_CV6,
		INPUTS_LEN
	};
	enum OutputId { OUT_LEFT, OUT_RIGHT, OUT_CV_L, OUT_CV_R, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	struct LogQuantity : ParamQuantity {
		float minV = 20.f;
		float maxV = 20000.f;
		int formatMode = 0; // 0 Hz/kHz, 1 ms/s, 2 plain Hz
		float fracToVal(float f) const { return minV * std::pow(maxV / minV, tClamp01(f)); }
		float valToFrac(float v) const {
			v = tClampf(v, minV, maxV);
			return tClamp01(std::log(v / minV) / std::log(maxV / minV));
		}
		std::string getDisplayValueString() override {
			float v = fracToVal(getValue());
			if (formatMode == 1) {
				if (v < 1.f) return string::f("%.0f ms", (double) std::round(v * 1000.f));
				return string::f("%.2f s", (double) v);
			}
			if (formatMode == 2) return string::f("%.2f Hz", (double) v);
			if (v >= 1000.f) return string::f("%.2f kHz", (double) (v / 1000.f));
			return string::f("%.0f Hz", (double) std::round(v));
		}
		float getDisplayValue() override { return fracToVal(getValue()); }
		void setDisplayValue(float v) override { setValue(valToFrac(v)); }
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = tParseFloat(s, &ok);
			if (!ok) return;
			if (formatMode == 1 && s.find("ms") != std::string::npos) v /= 1000.f;
			if (formatMode == 0 && s.find("kHz") != std::string::npos) v *= 1000.f;
			setValue(valToFrac(v));
		}
	};
	struct StepSelectQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Tornado*>(module);
			int step = tClampi((int) std::round(getValue()), 1, 64);
			int idx = step - 1;
			int spb = 16;
			if (m) {
				int len = tClampi((int) std::round(m->params[Tornado::SEQ_LENGTH_PARAM].getValue()), 1, 64);
				spb = len > 32 ? 32 : std::max(len, 1);
			}
			int bar = idx / spb + 1;
			int inBar = idx % spb + 1;
			return string::f("Bar %d, step %d", bar, inBar);
		}
		float getDisplayValue() override { return getValue(); }
		void setDisplayValue(float v) override { setValue(tClampf(v, 1.f, 64.f)); }
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = tParseFloat(s, &ok);
			if (ok) setValue(tClampf(std::round(v), 1.f, 64.f));
		}
	};
	struct LengthQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int len = tClampi((int) std::round(getValue()), 1, 64);
			int bars = len <= 32 ? 1 : 2;
			return string::f("%d steps (%d bar%s)", len, bars, bars == 1 ? "" : "s");
		}
		float getDisplayValue() override { return getValue(); }
		void setDisplayValue(float v) override { setValue(tClampf(std::round(v), 1.f, 64.f)); }
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = tParseFloat(s, &ok);
			if (ok) setValue(tClampf(std::round(v), 1.f, 64.f));
		}
	};
	// FX parameters speak their per-algorithm manual names and real
	// units (ms / semitones / bits / Hz / %) from the current algorithm.
	// Read-only transport status: speaks the playing position.
	struct StatusQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Tornado*>(module);
			if (!m) return "Sequencer stopped";
			int len = m->seqLength();
			int spb = m->stepsPerBar();
			int bar = m->playStep / spb + 1;
			int inBar = m->playStep % spb + 1;
			bool run = m->params[Tornado::SEQ_RUN_PARAM].getValue() > 0.5f;
			if (m->recordArmed) return string::f("Recording, bar %d step %d of %d", bar, inBar, len);
			if (run) return string::f("Playing, bar %d step %d of %d", bar, inBar, len);
			return string::f("Stopped at bar %d step %d of %d", bar, inBar, len);
		}
		float getDisplayValue() override { return 0.f; }
		void setDisplayValue(float) override {}
		void setDisplayValueString(std::string) override {}
	};
	struct BpmQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return string::f("%d BPM", (int) std::round(getValue()));
		}
		float getDisplayValue() override { return getValue(); }
		void setDisplayValue(float v) override { setValue(tClampf(std::round(v), 20.f, 330.f)); }
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = tParseFloat(s, &ok);
			if (ok) setValue(tClampf(std::round(v), 20.f, 330.f));
		}
	};
	// FX parameters speak their per-algorithm manual names and real
	// units (ms / semitones / bits / Hz / %) from the current algorithm.
	struct FxParamQuantity : ParamQuantity {
		int slot = 0;
		int algoNow() const {
			auto* m = dynamic_cast<Tornado*>(module);
			if (!m) return 0;
			return tClampi((int) std::round(m->params[Tornado::FX_ALGORITHM_PARAM].getValue()), 0, 15);
		}
		std::string getDisplayValueString() override {
			return tornadoFxParamDisplay(algoNow(), slot, tClamp01(getValue()));
		}
		float getDisplayValue() override { return getValue(); }
		void setDisplayValue(float v) override { setValue(tClamp01(v)); }
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = tParseFloat(s, &ok);
			if (!ok) return;
			setValue(tornadoFx01FromDisp(algoNow(), slot, v));
		}
	};

	struct Adsr {
		float level = 0.f;
		int stage = 0; // 0 idle, 1 attack, 2 decay, 3 sustain, 4 release
		int seg = 0;
		void trigger() { stage = 1; seg = 0; }
		void reset() { level = 0.f; stage = 0; seg = 0; }
		static float coeff(float sec, float sr) {
			float t = std::max(sec, 1e-4f);
			return std::exp(-4.f / (t * std::max(sr, 1.f)));
		}
		static int segSamples(float sec, float sr) {
			return std::max(1, (int) std::round(std::max(sec, 1e-4f) * sr));
		}
		float process(bool gate, float aSec, float dSec, float sus, float rSec, float sr) {
			sus = tClamp01(sus);
			if (!gate && stage >= 1 && stage <= 3) { stage = 4; seg = 0; }
			switch (stage) {
				case 1: {
					float c = coeff(aSec, sr);
					level += (1.f - c) * (1.f - level);
					if (++seg >= segSamples(aSec, sr) || level >= 0.999f) { level = 1.f; stage = 2; seg = 0; }
					break;
				}
				case 2: {
					float c = coeff(dSec, sr);
					level += (1.f - c) * (sus - level);
					if (++seg >= segSamples(dSec, sr) || std::fabs(level - sus) < 0.001f) { level = sus; stage = 3; seg = 0; }
					break;
				}
				case 3: {
					float c = coeff(0.03f, sr);
					level += (1.f - c) * (sus - level);
					break;
				}
				case 4: {
					float c = coeff(rSec, sr);
					level += (1.f - c) * (0.f - level);
					if (++seg >= segSamples(rSec, sr) || level <= 0.001f) { level = 0.f; stage = 0; seg = 0; }
					break;
				}
				default: level = 0.f; break;
			}
			level = tClamp01(level);
			return level;
		}
	};

	// Morphing four-pole ZDF filter core (four cascaded trapezoidal
	// one-poles, BlueStar ladder pattern). Taps: LP = y4,
	// BP = 1.5*(y2-y4), HP = u - 4*y1 + 6*y2 - 4*y3 + y4 (binomial);
	// Notch = LP+HP. Shape interpolates tap weights between the four
	// manual shapes. Global feedback is taken from the previous
	// sample's y4, which gives self-oscillation at high resonance.
	struct FilterCore {
		double s[4] = {0.0, 0.0, 0.0, 0.0};
		double up[4] = {0.0, 0.0, 0.0, 0.0};
		double prevY4 = 0.0;
		float fol = 0.f;
		float smoothHz = 200.f;
		bool smoothInit = false;
		void reset() {
			for (int i = 0; i < 4; i++) { s[i] = 0.0; up[i] = 0.0; }
			prevY4 = 0.0; fol = 0.f; smoothHz = 200.f; smoothInit = false;
		}
		static double stage(double& s, double& uPrev, double u, double g) {
			double y = ((1.0 - g) * s + g * (u + uPrev)) / (1.0 + g);
			uPrev = u;
			s = y;
			if (!std::isfinite(y)) { s = 0.0; uPrev = 0.0; return 0.0; }
			return y;
		}
		float process(float in, float hz, float effQ01, float effRes01, float shapeF, float sr) {
			float gD = (float) std::tan(3.14159265358979 * (double) tClampf(hz, 10.f, sr * 0.45f) / (double) std::max(sr, 1.f));
			double g = std::isfinite(gD) && gD > 0.f ? (double) gD : 0.0;
			float fbTotal = tClampf(effRes01 * 4.2f + effQ01 * 1.1f, 0.f, 4.25f);
			double u = (double) tSan(in) - (double) fbTotal * prevY4;
			double y[4];
			double cur = u;
			for (int i = 0; i < 4; i++) {
				y[i] = stage(s[i], up[i], cur, g);
				y[i] = std::tanh(y[i] * 1.15) * 0.8695652174;
				if (!std::isfinite(y[i])) { y[i] = 0.0; s[i] = 0.0; }
				cur = y[i];
			}
			prevY4 = y[3];
			float lp = (float) y[3];
			float bp = (float) ((y[1] - y[3]) * 1.5);
			float hp = (float) (u - 4.0 * y[0] + 6.0 * y[1] - 4.0 * y[2] + y[3]);
			// Tap weights per integer shape: [LP, BP, HP]; Notch = LP+HP.
			static const float w[4][3] = {{1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, 1.f, 0.f}, {1.f, 0.f, 1.f}};
			float sf = tClampf(shapeF, 0.f, 3.f);
			int i = (int) std::floor(sf);
			if (i > 2) i = 2;
			float f = sf - (float) i;
			if (sf >= 2.999f) { i = 3; f = 0.f; }
			float wlp = w[i][0] * (1.f - f) + w[std::min(i + 1, 3)][0] * f;
			float wbp = w[i][1] * (1.f - f) + w[std::min(i + 1, 3)][1] * f;
			float whp = w[i][2] * (1.f - f) + w[std::min(i + 1, 3)][2] * f;
			float out = lp * wlp + bp * wbp + hp * whp;
			if (!std::isfinite(out)) { reset(); return 0.f; }
			return tSan(out);
		}
		float updateFollower(float sig, float sr) {
			float c = std::exp(-1.f / (0.01f * std::max(sr, 1.f)));
			fol += (1.f - c) * (std::fabs(tSan(sig)) - fol);
			fol = tSan(fol);
			if (fol < 0.f) fol = 0.f;
			if (fol > 4.f) fol = 4.f;
			return fol;
		}
	};

	struct Lfo {
		double phase = 0.0;
		double prevPhase = -1.0;
		float randTarget = 0.f;
		float slewState = 0.f;
		void reset() { phase = 0.0; prevPhase = -1.0; randTarget = 0.f; slewState = 0.f; }
		void retrigger() { phase = 0.0; prevPhase = -1.0; }
		float value(int shape, float rateHz, float sr, std::mt19937& rng) {
			phase += (double) (std::max(rateHz, 0.f) / std::max(sr, 1.f));
			if (phase >= 1.0) phase -= std::floor(phase);
			double p = phase - std::floor(phase);
			if (prevPhase < 0.0 || p < prevPhase - 1e-12) {
				randTarget = std::uniform_real_distribution<float>(-1.f, 1.f)(rng);
			}
			prevPhase = p;
			int fam = tClampi(shape, 0, 63) % 8;
			int var = tClampi(shape, 0, 63) / 8;
			float duty = 0.15f + 0.1f * (float) var; // offset-square family variants
			double pp = std::fmod(p + (double) var * 0.125, 1.0);
			float out = 0.f;
			switch (fam) {
				case 0: out = (float) std::sin(pp * 6.283185307179586); break;
				case 1: out = (float) (pp < 0.5 ? (4.0 * pp - 1.0) : (3.0 - 4.0 * pp)); break;
				case 2: out = (float) (2.0 * pp - 1.0); break;
				case 3: out = (float) (1.0 - 2.0 * pp); break;
				case 4: out = pp < 0.5 ? 1.f : -1.f; break;
				case 5: out = pp < duty ? 1.f : -1.f; break;
				case 6: out = randTarget; break;
				default: {
					float tau = 0.01f + 0.02f * (float) var;
					float c = std::exp(-1.f / (tau * std::max(sr, 1.f)));
					slewState += (1.f - c) * (randTarget - slewState);
					out = tSan(slewState);
					break;
				}
			}
			return tSan(out);
		}
	};

	struct StepVals {
		float f1CutHz = 200.f, f1Q = 0.2f, f1Res = 0.f;
		float f2CutHz = 200.f, f2Q = 0.2f, f2Res = 0.f;
	};
	struct CvAssign { int dest = 0; float amount = 0.f; };

	Adsr filEnv, vcaEnv;
	FilterCore filt1, filt2;
	Lfo lfo1, lfo2;
	TornadoFx fx;
	std::mt19937 rng;
	StepVals patternStore[64];
	StepVals undoStore[64];
	CvAssign cvAssign[6];
	// Sequencer state.
	int playStep = 0;
	float seqPhaseSec = 0.f;
	int clockPulseCount = 0;
	bool recordArmed = false;
	bool prevResetBtn = false, prevRecordBtn = false, prevUndoBtn = false;
	bool prevGateHigh = false;
	bool prevClockHigh = false;
	// Focused editor sync state.
	int lastStepSel = -1;
	int lastCvSel = -1;
	float lastEdF1C = -1.f, lastEdF1Q = -1.f, lastEdF1R = -1.f;
	float lastEdF2C = -1.f, lastEdF2Q = -1.f, lastEdF2R = -1.f;
	float lastCvDest = -1.f, lastCvAmt = 0.f;
	// Last effective values (for Record snapshots and CV outputs).
	float lastEffF1Hz = 200.f, lastEffF1Q = 0.2f, lastEffF1Res = 0.f;
	float lastEffF2Hz = 200.f, lastEffF2Q = 0.2f, lastEffF2Res = 0.f;
	float prevFxOutL = 0.f, prevFxOutR = 0.f;
	float noiseLp = 0.f;
	// MIDI mono last-note state (held-note stack).
	std::vector<int> midiStack;
	float midiVelByNote[128] = {};
	int midiLastNote = 60;
	float midiLastVel = 1.f;
	midi::InputQueue midiInput;

	Tornado() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(TOPOLOGY_PARAM, 0.f, 4.f, 0.f, "Filter Routing",
			{"Stereo", "Parallel", "Serial", "Feedback", "Feedback Parallel"});
		configSwitch(INPUT_ROUTING_PARAM, 0.f, 2.f, 0.f, "Input Routing",
			{"Filter+FX", "FX Solo", "Filter Only"});
		configParam(NOISE_LEVEL_PARAM, 0.f, 1.f, 0.f, "Noise Level", " %", 0.f, 100.f);
		configSwitch(F1_SHAPE_PARAM, 0.f, 3.f, 0.f, "Filter 1 Shape",
			{"Low-pass", "High-pass", "Band-pass", "Notch"});
		configParam<LogQuantity>(F1_CUTOFF_PARAM, 0.f, 1.f, 0.333333f, "Filter 1 Cutoff", " Hz");
		configParam(F1_Q_PARAM, 0.f, 1.f, 0.2f, "Filter 1 Q", " %", 0.f, 100.f);
		configParam(F1_RES_PARAM, 0.f, 1.f, 0.f, "Filter 1 Resonance", " %", 0.f, 100.f);
		configParam<LogQuantity>(F1_LFO_RATE_PARAM, 0.f, 1.f, 0.2128f, "Filter 1 LFO Rate", " Hz");
		configSwitch(F1_LFO_WAVE_PARAM, 0.f, 63.f, 0.f, "Filter 1 LFO Wave", tornadoLfoNames());
		configParam(F1_LFO_AMT_PARAM, 0.f, 1.f, 0.f, "Filter 1 LFO Amount", " %", 0.f, 100.f);
		configParam(F1_ENVFOL_AMT_PARAM, -1.f, 1.f, 0.f, "Filter 1 Envelope Follower Amount", " %", 0.f, 100.f);
		configSwitch(F2_SHAPE_PARAM, 0.f, 3.f, 0.f, "Filter 2 Shape",
			{"Low-pass", "High-pass", "Band-pass", "Notch"});
		configParam<LogQuantity>(F2_CUTOFF_PARAM, 0.f, 1.f, 0.333333f, "Filter 2 Cutoff", " Hz");
		configParam(F2_Q_PARAM, 0.f, 1.f, 0.2f, "Filter 2 Q", " %", 0.f, 100.f);
		configParam(F2_RES_PARAM, 0.f, 1.f, 0.f, "Filter 2 Resonance", " %", 0.f, 100.f);
		configParam<LogQuantity>(F2_LFO_RATE_PARAM, 0.f, 1.f, 0.2128f, "Filter 2 LFO Rate", " Hz");
		configSwitch(F2_LFO_WAVE_PARAM, 0.f, 63.f, 0.f, "Filter 2 LFO Wave", tornadoLfoNames());
		configParam(F2_LFO_AMT_PARAM, 0.f, 1.f, 0.f, "Filter 2 LFO Amount", " %", 0.f, 100.f);
		configParam(F2_ENVFOL_AMT_PARAM, -1.f, 1.f, 0.f, "Filter 2 Envelope Follower Amount", " %", 0.f, 100.f);
		configParam<LogQuantity>(FIL_ENV_A_PARAM, 0.f, 1.f, 0.25f, "Filter Envelope Attack", " s");
		configParam<LogQuantity>(FIL_ENV_D_PARAM, 0.f, 1.f, 0.575f, "Filter Envelope Decay", " s");
		configParam(FIL_ENV_S_PARAM, 0.f, 1.f, 0.f, "Filter Envelope Sustain", " %", 0.f, 100.f);
		configParam<LogQuantity>(FIL_ENV_R_PARAM, 0.f, 1.f, 0.619f, "Filter Envelope Release", " s");
		configParam(FIL_ENV_AMT_L_PARAM, -1.f, 1.f, 0.f, "Filter Envelope Amount Left", " %", 0.f, 100.f);
		configParam(FIL_ENV_AMT_R_PARAM, -1.f, 1.f, 0.f, "Filter Envelope Amount Right", " %", 0.f, 100.f);
		configParam<LogQuantity>(VCA_ENV_A_PARAM, 0.f, 1.f, 0.25f, "VCA Envelope Attack", " s");
		configParam<LogQuantity>(VCA_ENV_D_PARAM, 0.f, 1.f, 0.575f, "VCA Envelope Decay", " s");
		configParam(VCA_ENV_S_PARAM, 0.f, 1.f, 1.f, "VCA Envelope Sustain", " %", 0.f, 100.f);
		configParam<LogQuantity>(VCA_ENV_R_PARAM, 0.f, 1.f, 0.619f, "VCA Envelope Release", " s");
		configParam(VCA_GAIN_PARAM, 0.f, 1.f, 1.f, "VCA Gain", " %", 0.f, 100.f);
		configSwitch(FX_ALGORITHM_PARAM, 0.f, 15.f, 5.f, "FX Algorithm",
			{"Chorus+Reverb", "Flanger+Reverb", "Tremolo+Reverb", "Pitch Shift",
			 "Pitch Echo", "Test (No FX)", "Reverb 1 Open", "Reverb 2 Dense",
			 "Stereo Delay", "Delay+Chorus", "Wave Guide 1", "Wave Guide 2",
			 "Bit Crusher", "Warp Tracker", "Warp 2", "Formant Voxer"});
		configParam<FxParamQuantity>(FX_PARAM1_PARAM, 0.f, 1.f, 0.5f, "FX Parameter 1");
		configParam<FxParamQuantity>(FX_PARAM2_PARAM, 0.f, 1.f, 0.5f, "FX Parameter 2");
		configParam<FxParamQuantity>(FX_PARAM3_PARAM, 0.f, 1.f, 0.5f, "FX Parameter 3");
		configParam(FX_FEEDBACK_PARAM, 0.f, 1.f, 0.f, "FX Feedback", " %", 0.f, 100.f);
		configSwitch(SEQ_RUN_PARAM, 0.f, 1.f, 1.f, "Sequencer Run", {"Off", "On"});
		configParam(SEQ_RESET_PARAM, 0.f, 1.f, 0.f, "Sequencer Reset");
		configParam<BpmQuantity>(SEQ_BPM_PARAM, 20.f, 330.f, 120.f, "Sequencer BPM", " BPM");
		configSwitch(SEQ_DIVISION_PARAM, 0.f, 5.f, 2.f, "Sequencer Division",
			{"Whole note", "Half note", "Quarter note", "Eighth note", "Sixteenth note", "32nd note"});
		configParam<LengthQuantity>(SEQ_LENGTH_PARAM, 1.f, 64.f, 16.f, "Sequencer Length");
		getParamQuantity(SEQ_LENGTH_PARAM)->snapEnabled = true;
		configParam(SEQ_RECORD_PARAM, 0.f, 1.f, 0.f, "Sequencer Record");
		configParam(SEQ_UNDO_PARAM, 0.f, 1.f, 0.f, "Sequencer Undo");
		configParam<StepSelectQuantity>(STEP_SELECT_PARAM, 1.f, 64.f, 1.f, "Sequencer Step");
		getParamQuantity(STEP_SELECT_PARAM)->snapEnabled = true;
		configParam<LogQuantity>(STEP_F1_CUTOFF_PARAM, 0.f, 1.f, 0.333333f, "Step Filter 1 Cutoff", " Hz");
		configParam(STEP_F1_Q_PARAM, 0.f, 1.f, 0.2f, "Step Filter 1 Q", " %", 0.f, 100.f);
		configParam(STEP_F1_RES_PARAM, 0.f, 1.f, 0.f, "Step Filter 1 Resonance", " %", 0.f, 100.f);
		configParam<LogQuantity>(STEP_F2_CUTOFF_PARAM, 0.f, 1.f, 0.333333f, "Step Filter 2 Cutoff", " Hz");
		configParam(STEP_F2_Q_PARAM, 0.f, 1.f, 0.2f, "Step Filter 2 Q", " %", 0.f, 100.f);
		configParam(STEP_F2_RES_PARAM, 0.f, 1.f, 0.f, "Step Filter 2 Resonance", " %", 0.f, 100.f);
		configParam(CV_SELECT_PARAM, 1.f, 6.f, 1.f, "Assignable CV Selector");
		getParamQuantity(CV_SELECT_PARAM)->snapEnabled = true;
		configSwitch(CV_DEST_PARAM, 0.f, 23.f, 0.f, "Assignable CV Destination",
			{"Off", "Filter 1 Cutoff", "Filter 1 Q", "Filter 1 Resonance", "Filter 1 Shape",
			 "Filter 1 LFO Rate", "Filter 1 LFO Amount", "Filter 1 LFO Waveform",
			 "Filter 2 Cutoff", "Filter 2 Q", "Filter 2 Resonance", "Filter 2 Shape",
			 "Filter 2 LFO Rate", "Filter 2 LFO Amount", "Filter 2 LFO Waveform",
			 "FX Parameter 1", "FX Parameter 2", "FX Parameter 3", "FX Feedback",
			 "FX Algorithm", "Noise Volume", "Metallic Noise",
			 "Cutoff Slide Filter 1", "Cutoff Slide Filter 2"});
		configParam(CV_AMOUNT_PARAM, -1.f, 1.f, 0.f, "Assignable CV Amount", " %", 0.f, 100.f);
		configParam(MASTER_VOLUME_PARAM, 0.f, 1.f, 1.f, "Master Volume", " %", 0.f, 100.f);
		configParam<StatusQuantity>(STATUS_PARAM, 0.f, 1.f, 0.f, "Sequencer Status");
		configSwitch(BYPASS_PARAM, 0.f, 1.f, 0.f, "Bypass", {"Off", "On"});

		auto setLog = [this](int pid, float lo, float hi, int mode) {
			if (auto* q = dynamic_cast<LogQuantity*>(getParamQuantity(pid))) {
				q->minV = lo;
				q->maxV = hi;
				q->formatMode = mode;
			}
		};
		setLog(F1_CUTOFF_PARAM, 20.f, 20000.f, 0);
		setLog(F2_CUTOFF_PARAM, 20.f, 20000.f, 0);
		setLog(STEP_F1_CUTOFF_PARAM, 20.f, 20000.f, 0);
		setLog(STEP_F2_CUTOFF_PARAM, 20.f, 20000.f, 0);
		setLog(F1_LFO_RATE_PARAM, 0.02f, 1000.f, 2);
		setLog(F2_LFO_RATE_PARAM, 0.02f, 1000.f, 2);
		setLog(FIL_ENV_A_PARAM, 0.001f, 10.f, 1);
		setLog(FIL_ENV_D_PARAM, 0.001f, 10.f, 1);
		setLog(FIL_ENV_R_PARAM, 0.001f, 10.f, 1);
		setLog(VCA_ENV_A_PARAM, 0.001f, 10.f, 1);
		setLog(VCA_ENV_D_PARAM, 0.001f, 10.f, 1);
		setLog(VCA_ENV_R_PARAM, 0.001f, 10.f, 1);
		// Slot-tagged FX quantities (slot identity fixed at construction).
		if (auto* q1 = dynamic_cast<FxParamQuantity*>(getParamQuantity(FX_PARAM1_PARAM))) q1->slot = 0;
		if (auto* q2 = dynamic_cast<FxParamQuantity*>(getParamQuantity(FX_PARAM2_PARAM))) q2->slot = 1;
		if (auto* q3 = dynamic_cast<FxParamQuantity*>(getParamQuantity(FX_PARAM3_PARAM))) q3->slot = 2;

		configInput(IN_LEFT, "Left Input");
		configInput(IN_RIGHT, "Right Input");
		configInput(IN_F1_CV, "Filter 1 CV Input");
		configInput(IN_F2_CV, "Filter 2 CV Input");
		configInput(IN_GATE, "Gate Input");
		configInput(IN_VCA_CV, "VCA CV Input");
		configInput(IN_CLOCK, "Clock Input");
		configInput(IN_CV1, "Assignable CV Input 1");
		configInput(IN_CV2, "Assignable CV Input 2");
		configInput(IN_CV3, "Assignable CV Input 3");
		configInput(IN_CV4, "Assignable CV Input 4");
		configInput(IN_CV5, "Assignable CV Input 5");
		configInput(IN_CV6, "Assignable CV Input 6");
		configOutput(OUT_LEFT, "Left Output");
		configOutput(OUT_RIGHT, "Right Output");
		configOutput(OUT_CV_L, "CV Output Left");
		configOutput(OUT_CV_R, "CV Output Right");

		initPatternDefaults();
		rng.seed((unsigned) rack::random::u32() ^ (unsigned) (uintptr_t) this);
	}

	void initPatternDefaults() {
		for (int i = 0; i < 64; i++) {
			patternStore[i] = StepVals();
			undoStore[i] = StepVals();
		}
		for (int i = 0; i < 6; i++) cvAssign[i] = CvAssign();
		lastStepSel = -1;
		lastCvSel = -1;
	}

	float paramVal(int pid) { return tSan(params[pid].getValue()); }
	int paramInt(int pid, int lo, int hi) { return tClampi((int) std::round(paramVal(pid)), lo, hi); }
	bool connected(int iid) { return inputs[iid].isConnected(); }
	float inVolts(int iid) { return connected(iid) ? tSan(inputs[iid].getVoltage()) : 0.f; }
	float logVal(int pid, float lo, float hi) {
		return tHzFromFrac(paramVal(pid), lo, hi);
	}
	float rndBipolar() { return std::uniform_real_distribution<float>(-1.f, 1.f)(rng); }
	int seqLength() { return paramInt(SEQ_LENGTH_PARAM, 1, 64); }
	int stepsPerBar() {
		int len = seqLength();
		return len > 32 ? 32 : std::max(len, 1);
	}

	void processMidi(int64_t frame) {
		midi::Message msg;
		while (midiInput.tryPop(&msg, frame)) {
			uint8_t st = msg.getStatus();
			if (st == 0x9 && msg.getValue() > 0) {
				int note = tClampi((int) msg.getNote(), 0, 127);
				midiStack.erase(std::remove(midiStack.begin(), midiStack.end(), note), midiStack.end());
				midiStack.push_back(note);
				midiVelByNote[note] = tClampf((float) msg.getValue() / 127.f, 0.f, 1.f);
				midiLastNote = note;
				midiLastVel = midiVelByNote[note];
			} else if (st == 0x8 || (st == 0x9 && msg.getValue() == 0)) {
				int note = (int) msg.getNote();
				midiStack.erase(std::remove(midiStack.begin(), midiStack.end(), note), midiStack.end());
				if (!midiStack.empty()) {
					midiLastNote = midiStack.back();
					midiLastVel = midiVelByNote[tClampi(midiLastNote, 0, 127)];
				}
			} else if (st == 0xb && (int) msg.getNote() == 123) {
				midiStack.clear(); // All Notes Off; sustain pedal CC 64 ignored by design
			}
		}
	}

	void onReset() override {
		Module::onReset();
		filEnv.reset();
		vcaEnv.reset();
		filt1.reset();
		filt2.reset();
		lfo1.reset();
		lfo2.reset();
		fx.resetAll();
		playStep = 0;
		seqPhaseSec = 0.f;
		clockPulseCount = 0;
		recordArmed = false;
		prevResetBtn = prevRecordBtn = prevUndoBtn = false;
		prevGateHigh = false;
		prevClockHigh = false;
		initPatternDefaults();
		lastEffF1Hz = lastEffF2Hz = 200.f;
		lastEffF1Q = lastEffF2Q = 0.2f;
		lastEffF1Res = lastEffF2Res = 0.f;
		prevFxOutL = prevFxOutR = 0.f;
		noiseLp = 0.f;
		midiStack.clear();
		for (float& v : midiVelByNote) v = 0.f;
		midiLastNote = 60;
		midiLastVel = 1.f;
	}

	// Focused step editor <-> pattern store sync.
	void syncStepEditor() {
		int sel = paramInt(STEP_SELECT_PARAM, 1, 64) - 1;
		if (sel != lastStepSel) {
			lastStepSel = sel;
			const StepVals& s = patternStore[sel];
			float fc1 = tFracFromHz(s.f1CutHz, 20.f, 20000.f);
			float fc2 = tFracFromHz(s.f2CutHz, 20.f, 20000.f);
			params[STEP_F1_CUTOFF_PARAM].setValue(fc1);
			params[STEP_F1_Q_PARAM].setValue(s.f1Q);
			params[STEP_F1_RES_PARAM].setValue(s.f1Res);
			params[STEP_F2_CUTOFF_PARAM].setValue(fc2);
			params[STEP_F2_Q_PARAM].setValue(s.f2Q);
			params[STEP_F2_RES_PARAM].setValue(s.f2Res);
			lastEdF1C = fc1; lastEdF1Q = s.f1Q; lastEdF1R = s.f1Res;
			lastEdF2C = fc2; lastEdF2Q = s.f2Q; lastEdF2R = s.f2Res;
			return;
		}
		float fc1 = paramVal(STEP_F1_CUTOFF_PARAM);
		float q1 = paramVal(STEP_F1_Q_PARAM);
		float r1 = paramVal(STEP_F1_RES_PARAM);
		float fc2 = paramVal(STEP_F2_CUTOFF_PARAM);
		float q2 = paramVal(STEP_F2_Q_PARAM);
		float r2 = paramVal(STEP_F2_RES_PARAM);
		if (std::fabs(fc1 - lastEdF1C) > 1e-9f || std::fabs(q1 - lastEdF1Q) > 1e-9f || std::fabs(r1 - lastEdF1R) > 1e-9f ||
			std::fabs(fc2 - lastEdF2C) > 1e-9f || std::fabs(q2 - lastEdF2Q) > 1e-9f || std::fabs(r2 - lastEdF2R) > 1e-9f) {
			StepVals& s = patternStore[sel];
			s.f1CutHz = tHzFromFrac(fc1, 20.f, 20000.f);
			s.f1Q = tClamp01(q1);
			s.f1Res = tClamp01(r1);
			s.f2CutHz = tHzFromFrac(fc2, 20.f, 20000.f);
			s.f2Q = tClamp01(q2);
			s.f2Res = tClamp01(r2);
			lastEdF1C = fc1; lastEdF1Q = q1; lastEdF1R = r1;
			lastEdF2C = fc2; lastEdF2Q = q2; lastEdF2R = r2;
		}
	}

	// Focused CV editor <-> assignable definitions sync.
	void syncCvEditor() {
		int sel = paramInt(CV_SELECT_PARAM, 1, 6) - 1;
		if (sel != lastCvSel) {
			lastCvSel = sel;
			float d = (float) cvAssign[sel].dest;
			float a = cvAssign[sel].amount;
			params[CV_DEST_PARAM].setValue(d);
			params[CV_AMOUNT_PARAM].setValue(a);
			lastCvDest = d;
			lastCvAmt = a;
			return;
		}
		float d = paramVal(CV_DEST_PARAM);
		float a = paramVal(CV_AMOUNT_PARAM);
		if (std::fabs(d - lastCvDest) > 1e-9f || std::fabs(a - lastCvAmt) > 1e-9f) {
			cvAssign[sel].dest = tClampi((int) std::round(d), 0, 23);
			cvAssign[sel].amount = tClampf(a, -1.f, 1.f);
			lastCvDest = d;
			lastCvAmt = a;
		}
	}

	void advanceSequencer(float dt) {
		int len = seqLength();
		int prevStep = playStep;
		playStep = (playStep + 1) % std::max(len, 1);
		if (playStep >= len) playStep = 0;
		if (recordArmed) {
			StepVals& s = patternStore[tClampi(prevStep, 0, 63)];
			s.f1CutHz = lastEffF1Hz; s.f1Q = lastEffF1Q; s.f1Res = lastEffF1Res;
			s.f2CutHz = lastEffF2Hz; s.f2Q = lastEffF2Q; s.f2Res = lastEffF2Res;
			(void) dt;
		}
	}

	void process(const ProcessArgs& args) override {
		(void) paramVal(STATUS_PARAM); // read-only speakable status; quantity speaks state
		processMidi(args.frame);
		float sr = std::max(args.sampleRate, 1.f);
		float dt = 1.f / sr;

		// --- Focused editors ---
		syncStepEditor();
		syncCvEditor();

		// --- Sequencer buttons (edge-triggered) ---
		bool resetBtn = paramVal(SEQ_RESET_PARAM) > 0.5f;
		bool recordBtn = paramVal(SEQ_RECORD_PARAM) > 0.5f;
		bool undoBtn = paramVal(SEQ_UNDO_PARAM) > 0.5f;
		if (resetBtn && !prevResetBtn) {
			playStep = 0;
			seqPhaseSec = 0.f;
			clockPulseCount = 0;
			recordArmed = false;
		}
		if (recordBtn && !prevRecordBtn) {
			if (recordArmed) {
				recordArmed = false;
			} else {
				for (int i = 0; i < 64; i++) undoStore[i] = patternStore[i];
				recordArmed = true;
			}
		}
		if (undoBtn && !prevUndoBtn) {
			for (int i = 0; i < 64; i++) patternStore[i] = undoStore[i];
			recordArmed = false;
			lastStepSel = -1; // force editor reload from restored store
		}
		prevResetBtn = resetBtn;
		prevRecordBtn = recordBtn;
		prevUndoBtn = undoBtn;

		bool seqRun = paramVal(SEQ_RUN_PARAM) > 0.5f;
		float bpm = tClampf(paramVal(SEQ_BPM_PARAM), 20.f, 330.f);
		int division = paramInt(SEQ_DIVISION_PARAM, 0, 5);
		int length = seqLength();

		// --- Gate / MIDI trigger ---
		bool gatePatched = connected(IN_GATE);
		bool midiActive = !midiStack.empty();
		bool gateHigh = gatePatched ? (inVolts(IN_GATE) >= 1.f) : midiActive;
		bool gateRising = gateHigh && !prevGateHigh;
		if (gateRising) {
			filEnv.trigger();
			vcaEnv.trigger();
			lfo1.retrigger();
			lfo2.retrigger();
		}
		prevGateHigh = gateHigh;

		float midiOct = midiActive ? tClampf(((float) midiLastNote - 60.f) / 12.f, -4.f, 4.f) : 0.f;

		// --- Envelopes ---
		float filA = logVal(FIL_ENV_A_PARAM, 0.001f, 10.f);
		float filD = logVal(FIL_ENV_D_PARAM, 0.001f, 10.f);
		float filR = logVal(FIL_ENV_R_PARAM, 0.001f, 10.f);
		float vcaA = logVal(VCA_ENV_A_PARAM, 0.001f, 10.f);
		float vcaD = logVal(VCA_ENV_D_PARAM, 0.001f, 10.f);
		float vcaR = logVal(VCA_ENV_R_PARAM, 0.001f, 10.f);
		float filEnvOut = filEnv.process(gateHigh, filA, filD, paramVal(FIL_ENV_S_PARAM), filR, sr);
		float vcaEnvOut = vcaEnv.process(gateHigh, vcaA, vcaD, paramVal(VCA_ENV_S_PARAM), vcaR, sr);
		float velFactor = 1.f;
		if (midiActive && !gatePatched) velFactor = 0.15f + 0.85f * tClamp01(midiLastVel);
		float vcaKnob = tClamp01(paramVal(VCA_GAIN_PARAM));

		// --- Assignable CV contributions (destinations 0..23) ---
		float addCut1Oct = 0.f, addCut2Oct = 0.f;
		float addQ1 = 0.f, addQ2 = 0.f, addRes1 = 0.f, addRes2 = 0.f;
		float addShape1 = 0.f, addShape2 = 0.f;
		float addRate1Oct = 0.f, addRate2Oct = 0.f;
		float addLfoAmt1 = 0.f, addLfoAmt2 = 0.f;
		float addWave1 = 0.f, addWave2 = 0.f;
		float addFxP[3] = {0.f, 0.f, 0.f};
		float addFxFb = 0.f, addFxAlgo = 0.f, addNoise = 0.f, addMetal = 0.f;
		float addSlide1 = 0.f, addSlide2 = 0.f;
		static const int cvInputIds[6] = {IN_CV1, IN_CV2, IN_CV3, IN_CV4, IN_CV5, IN_CV6};
		for (int i = 0; i < 6; i++) {
			int dest = cvAssign[i].dest;
			float amt = cvAssign[i].amount;
			if (dest == 0 || amt == 0.f) continue;
			float cv = connected(cvInputIds[i]) ? tClampf(inVolts(cvInputIds[i]), -10.f, 10.f) : 0.f;
			float c = tClampf(cv / 5.f, -2.f, 2.f) * amt;
			switch (dest) {
				case 1: addCut1Oct += c * 2.f; break;
				case 2: addQ1 += c; break;
				case 3: addRes1 += c; break;
				case 4: addShape1 += c * 3.f; break;
				case 5: addRate1Oct += c * 2.f; break;
				case 6: addLfoAmt1 += c; break;
				case 7: addWave1 += c * 12.f; break;
				case 8: addCut2Oct += c * 2.f; break;
				case 9: addQ2 += c; break;
				case 10: addRes2 += c; break;
				case 11: addShape2 += c * 3.f; break;
				case 12: addRate2Oct += c * 2.f; break;
				case 13: addLfoAmt2 += c; break;
				case 14: addWave2 += c * 12.f; break;
				case 15: addFxP[0] += c; break;
				case 16: addFxP[1] += c; break;
				case 17: addFxP[2] += c; break;
				case 18: addFxFb += c; break;
				case 19: addFxAlgo += c * 15.f; break;
				case 20: addNoise += c; break;
				case 21: addMetal += c; break;
				case 22: addSlide1 += c; break;
				case 23: addSlide2 += c; break;
				default: break;
			}
		}

		// --- Knob/step bases ---
		bool playing = seqRun;
		int pStep = tClampi(playStep, 0, 63);
		const StepVals& cur = patternStore[pStep];
		float f1BaseHz = playing ? cur.f1CutHz : logVal(F1_CUTOFF_PARAM, 20.f, 20000.f);
		float f2BaseHz = playing ? cur.f2CutHz : logVal(F2_CUTOFF_PARAM, 20.f, 20000.f);
		float f1BaseQ = playing ? cur.f1Q : paramVal(F1_Q_PARAM);
		float f2BaseQ = playing ? cur.f2Q : paramVal(F2_Q_PARAM);
		float f1BaseRes = playing ? cur.f1Res : paramVal(F1_RES_PARAM);
		float f2BaseRes = playing ? cur.f2Res : paramVal(F2_RES_PARAM);
		float f1EffQ = tClamp01(f1BaseQ + addQ1);
		float f2EffQ = tClamp01(f2BaseQ + addQ2);
		float f1EffRes = tClamp01(f1BaseRes + addRes1);
		float f2EffRes = tClamp01(f2BaseRes + addRes2);
		float f1Shape = tClampf(paramVal(F1_SHAPE_PARAM) + addShape1, 0.f, 3.f);
		float f2Shape = tClampf(paramVal(F2_SHAPE_PARAM) + addShape2, 0.f, 3.f);
		float f1LfoRate = tClampf(logVal(F1_LFO_RATE_PARAM, 0.02f, 1000.f) * std::pow(2.f, tClampf(addRate1Oct, -6.f, 6.f)), 0.02f, 1000.f);
		float f2LfoRate = tClampf(logVal(F2_LFO_RATE_PARAM, 0.02f, 1000.f) * std::pow(2.f, tClampf(addRate2Oct, -6.f, 6.f)), 0.02f, 1000.f);
		int f1Wave = tClampi((int) std::round(paramVal(F1_LFO_WAVE_PARAM) + addWave1), 0, 63);
		int f2Wave = tClampi((int) std::round(paramVal(F2_LFO_WAVE_PARAM) + addWave2), 0, 63);
		float f1LfoAmt = tClamp01(paramVal(F1_LFO_AMT_PARAM) + addLfoAmt1);
		float f2LfoAmt = tClamp01(paramVal(F2_LFO_AMT_PARAM) + addLfoAmt2);
		float lfo1Out = lfo1.value(f1Wave, f1LfoRate, sr, rng);
		float lfo2Out = lfo2.value(f2Wave, f2LfoRate, sr, rng);

		// --- Audio inputs (volts/5 domain; Right normalled to Left) ---
		float inLraw = connected(IN_LEFT) ? inVolts(IN_LEFT) : 0.f;
		float inRraw = connected(IN_RIGHT) ? inVolts(IN_RIGHT) : inLraw;
		float dryL = tSan(inLraw * 0.2f);
		float dryR = tSan(inRraw * 0.2f);

		if (paramVal(BYPASS_PARAM) > 0.5f) {
			// Global dry-through bypass: original unaffected audio passes through to outputs.
			outputs[OUT_LEFT].setVoltage(tClampf(tSan(inLraw), -10.f, 10.f));
			outputs[OUT_RIGHT].setVoltage(tClampf(tSan(inRraw), -10.f, 10.f));
			outputs[OUT_CV_L].setVoltage(0.f);
			outputs[OUT_CV_R].setVoltage(0.f);
			return;
		}

		// --- Noise ---
		float noiseVol = tClamp01(paramVal(NOISE_LEVEL_PARAM) + addNoise);
		float metalAmt = tClamp01(addMetal);
		float noiseRaw = rndBipolar();
		noiseLp += 0.12f * (noiseRaw - noiseLp);
		float noiseSig = noiseRaw * noiseVol * 0.5f + (noiseRaw - noiseLp) * metalAmt * 0.5f;
		noiseSig = tSan(noiseSig);

		// --- FX parameters with assignable modulation ---
		int fxAlgo = tClampi((int) std::round(paramVal(FX_ALGORITHM_PARAM) + addFxAlgo), 0, 15);
		float fxP1 = tClamp01(paramVal(FX_PARAM1_PARAM) + addFxP[0]);
		float fxP2 = tClamp01(paramVal(FX_PARAM2_PARAM) + addFxP[1]);
		float fxP3 = tClamp01(paramVal(FX_PARAM3_PARAM) + addFxP[2]);
		float fxFbAmt = tClampf(paramVal(FX_FEEDBACK_PARAM) + addFxFb, 0.f, 0.9f);
		int routing = paramInt(INPUT_ROUTING_PARAM, 0, 2);
		int topology = paramInt(TOPOLOGY_PARAM, 0, 4);

		// --- Effective cutoffs (needs follower states from last sample) ---
		float fol1 = filt1.fol;
		float fol2 = filt2.fol;
		float f1FolN = tClampf(fol1, 0.f, 1.f);
		float f2FolN = tClampf(fol2, 0.f, 1.f);
		float f1CvOct = connected(IN_F1_CV) ? tClampf(inVolts(IN_F1_CV), -10.f, 10.f) : 0.f;
		float f2CvOct = connected(IN_F2_CV) ? tClampf(inVolts(IN_F2_CV), -10.f, 10.f) : 0.f;
		float oct1 = f1CvOct + midiOct
			+ filEnvOut * paramVal(FIL_ENV_AMT_L_PARAM) * 4.f
			+ lfo1Out * f1LfoAmt * 2.f
			+ f1FolN * paramVal(F1_ENVFOL_AMT_PARAM) * 2.f
			+ addCut1Oct;
		float oct2 = f2CvOct + midiOct
			+ filEnvOut * paramVal(FIL_ENV_AMT_R_PARAM) * 4.f
			+ lfo2Out * f2LfoAmt * 2.f
			+ f2FolN * paramVal(F2_ENVFOL_AMT_PARAM) * 2.f
			+ addCut2Oct;
		float fcMax = std::min(20000.f, sr * 0.45f);
		float targetF1 = tClampf(f1BaseHz * std::pow(2.f, tClampf(tSan(oct1), -9.f, 9.f)), 10.f, fcMax);
		float targetF2 = tClampf(f2BaseHz * std::pow(2.f, tClampf(tSan(oct2), -9.f, 9.f)), 10.f, fcMax);
		// Cutoff slide: assignable-only one-pole smoothing (tau <= 0.25 s).
		auto applySlide = [&](FilterCore& fc, float target, float slideSum) {
			float tau = tClamp01(slideSum) * 0.25f;
			if (!fc.smoothInit) { fc.smoothHz = target; fc.smoothInit = true; }
			if (tau > 0.0001f) {
				float c = std::exp(-1.f / (tau * sr));
				fc.smoothHz += (1.f - c) * (target - fc.smoothHz);
			} else {
				fc.smoothHz = target;
			}
			fc.smoothHz = tClampf(fc.smoothHz, 10.f, fcMax);
			return fc.smoothHz;
		};
		float effF1Hz = applySlide(filt1, targetF1, addSlide1);
		float effF2Hz = applySlide(filt2, targetF2, addSlide2);
		lastEffF1Hz = effF1Hz; lastEffF1Q = f1EffQ; lastEffF1Res = f1EffRes;
		lastEffF2Hz = effF2Hz; lastEffF2Q = f2EffQ; lastEffF2Res = f2EffRes;

		// --- Topology matrix + filter inputs ---
		float fbL = prevFxOutL * fxFbAmt;
		float fbR = prevFxOutR * fxFbAmt;
		float monoIn = (dryL + dryR) * 0.5f;
		float f1In = 0.f, f2In = 0.f;
		float fOutL = 0.f, fOutR = 0.f;
		float filtOut1 = 0.f, filtOut2 = 0.f;
		if (routing == 1) {
			// FX Solo: filters see silence (plus noise), output is FX only.
			f1In = noiseSig; f2In = noiseSig;
			filtOut1 = filt1.process(f1In, effF1Hz, f1EffQ, f1EffRes, f1Shape, sr);
			filtOut2 = filt2.process(f2In, effF2Hz, f2EffQ, f2EffRes, f2Shape, sr);
			(void) filtOut1; (void) filtOut2;
			fOutL = 0.f; fOutR = 0.f;
		} else {
			switch (topology) {
				case 0: // Stereo
					f1In = dryL + noiseSig + fbL;
					f2In = dryR + noiseSig + fbR;
					break;
				case 1: // Parallel
					f1In = monoIn + noiseSig + (fbL + fbR) * 0.5f;
					f2In = monoIn + noiseSig + (fbL + fbR) * 0.5f;
					break;
				case 2: // Serial
					f1In = monoIn + noiseSig + fbL;
					f2In = 0.f; // filled from F1 output below (same sample)
					break;
				case 3: // Feedback
					f1In = monoIn + noiseSig + fbL + 0.5f * filt2.prevY4;
					f2In = 0.f;
					break;
				default: // Feedback Parallel
					f1In = monoIn + noiseSig + (fbL + fbR) * 0.5f + 0.3f * filt2.prevY4;
					f2In = monoIn + noiseSig + (fbL + fbR) * 0.5f;
					break;
			}
			filtOut1 = filt1.process(f1In, effF1Hz, f1EffQ, f1EffRes, f1Shape, sr);
			if (topology == 2 || topology == 3) {
				f2In = filtOut1 + noiseSig * 0.5f;
			}
			filtOut2 = filt2.process(f2In, effF2Hz, f2EffQ, f2EffRes, f2Shape, sr);
			if (topology == 0) {
				fOutL = filtOut1; fOutR = filtOut2;
			} else if (topology == 1 || topology == 4) {
				float m = (filtOut1 + filtOut2) * 0.5f;
				fOutL = m; fOutR = m;
			} else {
				fOutL = filtOut2; fOutR = filtOut2;
			}
		}
		// Envelope followers track each filter's own input.
		filt1.updateFollower(f1In, sr);
		filt2.updateFollower(f2In, sr);

		// --- FX section / routing ---
		float preL = 0.f, preR = 0.f;
		if (routing == 1) {
			preL = dryL; preR = dryR;
		} else {
			preL = fOutL; preR = fOutR;
		}
		float fxOutL = preL, fxOutR = preR;
		if (routing != 2) {
			fx.process(preL, preR, fxAlgo, fxP1, fxP2, fxP3, sr, fxOutL, fxOutR);
		}
		prevFxOutL = tSan(fxOutL);
		prevFxOutR = tSan(fxOutR);
		float sigL = fxOutL, sigR = fxOutR;

		// --- VCA (switching jack) + master ---
		float vcaGain = 0.f;
		if (connected(IN_VCA_CV)) {
			vcaGain = tClamp01(inVolts(IN_VCA_CV) / 5.f) * vcaKnob;
		} else {
			vcaGain = tClampf(vcaEnvOut * velFactor, 0.f, 1.5f) * vcaKnob;
		}
		float master = tClamp01(paramVal(MASTER_VOLUME_PARAM));
		float outL = tClampf(tSan(sigL * vcaGain * master * 5.f), -10.f, 10.f);
		float outR = tClampf(tSan(sigR * vcaGain * master * 5.f), -10.f, 10.f);
		// CV outputs: effective cutoff CV, 0 V = C4 (261.625565 Hz).
		float cvL = tClampf(std::log2(std::max(effF1Hz, 1.f) / 261.625565f), -10.f, 10.f);
		float cvR = tClampf(std::log2(std::max(effF2Hz, 1.f) / 261.625565f), -10.f, 10.f);
		outputs[OUT_LEFT].setVoltage(outL);
		outputs[OUT_RIGHT].setVoltage(outR);
		outputs[OUT_CV_L].setVoltage(tSan(cvL));
		outputs[OUT_CV_R].setVoltage(tSan(cvR));

		// --- Sequencer clock advance (end of sample; uses eff values) ---
		if (seqRun) {
			if (connected(IN_CLOCK)) {
				bool clkHigh = inVolts(IN_CLOCK) >= 1.f;
				if (clkHigh && !prevClockHigh) {
					clockPulseCount++;
					if (clockPulseCount >= kClockPulsesPerStep[division]) {
						clockPulseCount = 0;
						advanceSequencer(dt);
					}
				}
				prevClockHigh = clkHigh;
			} else {
				prevClockHigh = false;
				float stepDur = (60.f / bpm) * kDivisionBeats[division];
				seqPhaseSec += dt;
				while (stepDur > 0.f && seqPhaseSec >= stepDur) {
					seqPhaseSec -= stepDur;
					advanceSequencer(dt);
				}
			}
		} else {
			prevClockHigh = connected(IN_CLOCK) ? (inVolts(IN_CLOCK) >= 1.f) : false;
		}
		if (playStep >= length) playStep = 0;
	}

	json_t* stepsToJson(const StepVals* store) {
		json_t* arr = json_array();
		for (int i = 0; i < 64; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "f1c", json_real((double) store[i].f1CutHz));
			json_object_set_new(o, "f1q", json_real((double) store[i].f1Q));
			json_object_set_new(o, "f1r", json_real((double) store[i].f1Res));
			json_object_set_new(o, "f2c", json_real((double) store[i].f2CutHz));
			json_object_set_new(o, "f2q", json_real((double) store[i].f2Q));
			json_object_set_new(o, "f2r", json_real((double) store[i].f2Res));
			json_array_append_new(arr, o);
		}
		return arr;
	}
	void stepsFromJson(json_t* arr, StepVals* store) {
		if (!arr || !json_is_array(arr)) return;
		size_t n = std::min((size_t) 64, json_array_size(arr));
		for (size_t i = 0; i < n; i++) {
			json_t* o = json_array_get(arr, i);
			if (!o || !json_is_object(o)) continue;
			json_t* v;
			if ((v = json_object_get(o, "f1c")) && json_is_number(v)) store[i].f1CutHz = tClampf((float) json_number_value(v), 20.f, 20000.f);
			if ((v = json_object_get(o, "f1q")) && json_is_number(v)) store[i].f1Q = tClamp01((float) json_number_value(v));
			if ((v = json_object_get(o, "f1r")) && json_is_number(v)) store[i].f1Res = tClamp01((float) json_number_value(v));
			if ((v = json_object_get(o, "f2c")) && json_is_number(v)) store[i].f2CutHz = tClampf((float) json_number_value(v), 20.f, 20000.f);
			if ((v = json_object_get(o, "f2q")) && json_is_number(v)) store[i].f2Q = tClamp01((float) json_number_value(v));
			if ((v = json_object_get(o, "f2r")) && json_is_number(v)) store[i].f2Res = tClamp01((float) json_number_value(v));
		}
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "patternSteps", stepsToJson(patternStore));
		json_object_set_new(rootJ, "undoSteps", stepsToJson(undoStore));
		json_t* cvJ = json_array();
		for (int i = 0; i < 6; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "dest", json_integer(cvAssign[i].dest));
			json_object_set_new(o, "amount", json_real((double) cvAssign[i].amount));
			json_array_append_new(cvJ, o);
		}
		json_object_set_new(rootJ, "cvAssign", cvJ);
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		if (!rootJ) return;
		stepsFromJson(json_object_get(rootJ, "patternSteps"), patternStore);
		stepsFromJson(json_object_get(rootJ, "undoSteps"), undoStore);
		json_t* cvJ = json_object_get(rootJ, "cvAssign");
		if (cvJ && json_is_array(cvJ)) {
			size_t n = std::min((size_t) 6, json_array_size(cvJ));
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(cvJ, i);
				if (!o || !json_is_object(o)) continue;
				json_t* d = json_object_get(o, "dest");
				json_t* a = json_object_get(o, "amount");
				if (d && json_is_integer(d)) cvAssign[i].dest = tClampi((int) json_integer_value(d), 0, 23);
				if (a && json_is_number(a)) cvAssign[i].amount = tClampf((float) json_number_value(a), -1.f, 1.f);
			}
		}
		lastStepSel = -1;
		lastCvSel = -1;
		recordArmed = false;
	}
};

struct TornadoWidget : ModuleWidget {
	TornadoWidget(Tornado* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Tornado.svg")));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Row 1 (y=48): topology band, Filter 1 band
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(50.f, 48.f), module, Tornado::TOPOLOGY_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(140.f, 48.f), module, Tornado::INPUT_ROUTING_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 48.f), module, Tornado::NOISE_LEVEL_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(320.f, 48.f), module, Tornado::F1_SHAPE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 48.f), module, Tornado::F1_CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(500.f, 48.f), module, Tornado::F1_Q_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(590.f, 48.f), module, Tornado::F1_RES_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(680.f, 48.f), module, Tornado::F1_LFO_RATE_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(770.f, 48.f), module, Tornado::F1_LFO_WAVE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(860.f, 48.f), module, Tornado::F1_LFO_AMT_PARAM));

		// Row 2 (y=98): end of Filter 1, Filter 2 band, filter envelope start
		addParam(createParamCentered<RoundBlackKnob>(Vec(50.f, 98.f), module, Tornado::F1_ENVFOL_AMT_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(140.f, 98.f), module, Tornado::F2_SHAPE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 98.f), module, Tornado::F2_CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 98.f), module, Tornado::F2_Q_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 98.f), module, Tornado::F2_RES_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(500.f, 98.f), module, Tornado::F2_LFO_RATE_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(590.f, 98.f), module, Tornado::F2_LFO_WAVE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(680.f, 98.f), module, Tornado::F2_LFO_AMT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(770.f, 98.f), module, Tornado::F2_ENVFOL_AMT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(860.f, 98.f), module, Tornado::FIL_ENV_A_PARAM));

		// Row 3 (y=148): envelopes / VCA band
		addParam(createParamCentered<RoundBlackKnob>(Vec(50.f, 148.f), module, Tornado::FIL_ENV_D_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(140.f, 148.f), module, Tornado::FIL_ENV_S_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 148.f), module, Tornado::FIL_ENV_R_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 148.f), module, Tornado::FIL_ENV_AMT_L_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 148.f), module, Tornado::FIL_ENV_AMT_R_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(500.f, 148.f), module, Tornado::VCA_ENV_A_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(590.f, 148.f), module, Tornado::VCA_ENV_D_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(680.f, 148.f), module, Tornado::VCA_ENV_S_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(770.f, 148.f), module, Tornado::VCA_ENV_R_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(860.f, 148.f), module, Tornado::VCA_GAIN_PARAM));

		// Row 4 (y=198): FX band, sequencer transport band
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(50.f, 198.f), module, Tornado::FX_ALGORITHM_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(140.f, 198.f), module, Tornado::FX_PARAM1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 198.f), module, Tornado::FX_PARAM2_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 198.f), module, Tornado::FX_PARAM3_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 198.f), module, Tornado::FX_FEEDBACK_PARAM));
		addParam(createParamCentered<CKSS>(Vec(500.f, 198.f), module, Tornado::SEQ_RUN_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(590.f, 198.f), module, Tornado::SEQ_RESET_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(680.f, 198.f), module, Tornado::SEQ_BPM_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(770.f, 198.f), module, Tornado::SEQ_DIVISION_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(860.f, 198.f), module, Tornado::SEQ_LENGTH_PARAM));

		// Row 5 (y=248): record/undo, focused step editor, CV selector
		addParam(createParamCentered<VCVButton>(Vec(50.f, 248.f), module, Tornado::SEQ_RECORD_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(140.f, 248.f), module, Tornado::SEQ_UNDO_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(230.f, 248.f), module, Tornado::STEP_SELECT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 248.f), module, Tornado::STEP_F1_CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(410.f, 248.f), module, Tornado::STEP_F1_Q_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(500.f, 248.f), module, Tornado::STEP_F1_RES_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(590.f, 248.f), module, Tornado::STEP_F2_CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(680.f, 248.f), module, Tornado::STEP_F2_Q_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(770.f, 248.f), module, Tornado::STEP_F2_RES_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(860.f, 248.f), module, Tornado::CV_SELECT_PARAM));

		// Row 6 (y=298): CV editor, master, audio/CV inputs
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(50.f, 298.f), module, Tornado::CV_DEST_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(140.f, 298.f), module, Tornado::CV_AMOUNT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(230.f, 298.f), module, Tornado::MASTER_VOLUME_PARAM));
		addParam(createParamCentered<CKSS>(Vec(275.f, 298.f), module, Tornado::BYPASS_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(320.f, 298.f), module, Tornado::IN_LEFT));
		addInput(createInputCentered<PJ301MPort>(Vec(410.f, 298.f), module, Tornado::IN_RIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 298.f), module, Tornado::IN_F1_CV));
		addInput(createInputCentered<PJ301MPort>(Vec(590.f, 298.f), module, Tornado::IN_F2_CV));
		addInput(createInputCentered<PJ301MPort>(Vec(680.f, 298.f), module, Tornado::IN_GATE));
		addInput(createInputCentered<PJ301MPort>(Vec(770.f, 298.f), module, Tornado::IN_VCA_CV));
		addInput(createInputCentered<PJ301MPort>(Vec(860.f, 298.f), module, Tornado::IN_CLOCK));

		// Row 7 (y=340): assignable CV inputs, outputs
		addInput(createInputCentered<PJ301MPort>(Vec(50.f, 340.f), module, Tornado::IN_CV1));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 340.f), module, Tornado::IN_CV2));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 340.f), module, Tornado::IN_CV3));
		addInput(createInputCentered<PJ301MPort>(Vec(320.f, 340.f), module, Tornado::IN_CV4));
		addInput(createInputCentered<PJ301MPort>(Vec(410.f, 340.f), module, Tornado::IN_CV5));
		addInput(createInputCentered<PJ301MPort>(Vec(500.f, 340.f), module, Tornado::IN_CV6));
		addOutput(createOutputCentered<PJ301MPort>(Vec(590.f, 340.f), module, Tornado::OUT_LEFT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(680.f, 340.f), module, Tornado::OUT_RIGHT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(770.f, 340.f), module, Tornado::OUT_CV_L));
		addOutput(createOutputCentered<PJ301MPort>(Vec(860.f, 340.f), module, Tornado::OUT_CV_R));
		addParam(createParamCentered<RoundBlackKnob>(Vec(950.f, 340.f), module, Tornado::STATUS_PARAM));
	}

	void appendContextMenu(Menu* menu) override {
		auto* m = dynamic_cast<Tornado*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		{
			// Live transport status (speakable position while the menu is
			// open; the panel itself is fully populated by design).
			int len = m->seqLength();
			int spb = m->stepsPerBar();
			int bar = m->playStep / spb + 1;
			int inBar = m->playStep % spb + 1;
			bool run = m->params[Tornado::SEQ_RUN_PARAM].getValue() > 0.5f;
			std::string status = string::f("Sequencer status: bar %d, step %d of %d (%s%s)",
				bar, inBar, len, run ? "playing" : "stopped", m->recordArmed ? ", recording" : "");
			menu->addChild(createMenuItem(status, "", [=]() {}));
		}
		menu->addChild(createSubmenuItem("MIDI input device", m->midiInput.getDeviceName(m->midiInput.deviceId), [=](Menu* sub) {
			appendMidiMenu(sub, &m->midiInput);
		}));
	}
};

Model* modelTornado = createModel<Tornado, TornadoWidget>("Tornado");
