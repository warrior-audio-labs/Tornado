#pragma once
// Tornado FX section: 16 original algorithms (Warrior Audio Labs; no
// Spin Semiconductor or JoMoX code is used — functional equivalents are
// re-implemented here from the published program/parameter names).
// Internal domain: volts/5 (so +/-1 is +/-5 V), soft-clamped in/out.
// Display mapping: fxDispVal() is the single source of truth for the
// spoken FX parameter values; the DSP consumes the same mapping, so
// what VoiceOver speaks is what the algorithm hears.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static float fxSan(float v) { return std::isfinite(v) ? v : 0.f; }
static float fxClamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static float fxClampf(float v, float lo, float hi) { v = fxSan(v); return v < lo ? lo : (v > hi ? hi : v); }

static const char* const kTornadoAlgoNames[16] = {
	"Chorus+Reverb", "Flanger+Reverb", "Tremolo+Reverb", "Pitch Shift",
	"Pitch Echo", "Test (No FX)", "Reverb 1 Open", "Reverb 2 Dense",
	"Stereo Delay", "Delay+Chorus", "Wave Guide 1", "Wave Guide 2",
	"Bit Crusher", "Warp Tracker", "Warp 2", "Formant Voxer"
};
// Manual parameter names per program (Pitch Shift gains builder mix/
// feedback labels and Test's parameters are inert — documented
// deviations: the manual lists one parameter for Pitch Shift and none
// for Test; the clone keeps the frozen 3-parameter shape).
static const char* const kTornadoFxParamNames[16][3] = {
	{"Reverb Level", "Chorus Rate", "Chorus Mix"},
	{"Reverb Level", "Flanger Rate", "Flanger Mix"},
	{"Reverb Level", "Tremolo Rate", "Tremolo Mix"},
	{"Pitch Shift", "Pitch Shift Mix", "Pitch Shift Feedback"},
	{"Pitch Shift", "Delay Time", "Repetition"},
	{"Test Parameter 1 (unused)", "Test Parameter 2 (unused)", "Test Parameter 3 (unused)"},
	{"Reverb Time", "Reverb Highpass", "Reverb Lowpass"},
	{"Reverb Time", "Reverb Highpass", "Reverb Lowpass"},
	{"Delay Time L", "Delay Time R", "Pingpong"},
	{"Delay Time", "Delay Mix", "Chorus Mix"},
	{"Pipe Pitch", "Reflection Coefficient", "Lowpass Filter"},
	{"Pipe A Pitch", "Pipe B Pitch", "Reflection Coefficient"},
	{"Bit Depth", "Quantization Mix", "Crushed+Chorus Mix"},
	{"Tracking VCO", "VCO Mix", "VCO+Chorus Mix"},
	{"Pipes Pitch", "LFO Rate", "Warp Modulation"},
	{"Formant 1 Pitch", "Formant 2 Pitch", "Reverb Mix"}
};
// Display kinds: 0 percent, 1 ms (log), 2 semitones, 3 bits (inverted),
// 4 Hz (log).
static int tornadoFxKind(int algo, int slot) {
	switch (algo) {
		case 0: return slot == 1 ? 4 : 0;
		case 1: return slot == 1 ? 4 : 0;
		case 2: return slot == 1 ? 4 : 0;
		case 3: return slot == 0 ? 2 : 0;
		case 4: return slot == 0 ? 2 : (slot == 1 ? 1 : 0);
		case 5: return 0;
		case 6: case 7: return slot == 0 ? 1 : 0;
		case 8: return slot < 2 ? 1 : 0;
		case 9: return slot == 0 ? 1 : 0;
		case 10: return slot == 0 ? 4 : 0;
		case 11: return slot < 2 ? 4 : 0;
		case 12: return slot == 0 ? 3 : 0;
		case 13: return slot == 0 ? 2 : 0;
		case 14: return slot == 0 ? 4 : (slot == 1 ? 4 : 0);
		case 15: return slot < 2 ? 4 : 0;
		default: return 0;
	}
}
// Spoken/display numeric value for a 0..1 parameter position.
static float tornadoFxDispVal(int algo, int slot, float v01) {
	v01 = fxClamp01(v01);
	int kind = tornadoFxKind(algo, slot);
	if (kind == 0) return v01 * 100.f;
	if (kind == 2) return (v01 * 2.f - 1.f) * 12.f;
	if (kind == 3) return 24.f - fxClamp01((v01 <= 0.f) ? 0.f : v01) * 19.f; // 24..5 bits
	if (kind == 1) {
		float lo = 10.f, hi = (algo == 6 || algo == 7) ? 4000.f : 2000.f;
		if (algo == 4 || algo == 9) hi = 1500.f;
		return lo * std::pow(hi / lo, v01);
	}
	// kind 4: Hz, log mapped per parameter class.
	float lo = 0.05f, hi = 10.f;
	if (algo == 2 || algo == 14) hi = (algo == 14 && slot == 1) ? 20.f : 20.f;
	if (algo == 10 || algo == 11 || algo == 14) { lo = 50.f; hi = 2000.f; }
	if (algo == 15) { lo = 200.f; hi = 3000.f; }
	if (algo == 14 && slot == 0) { lo = 50.f; hi = 2000.f; }
	if (algo == 14 && slot == 1) { lo = 0.05f; hi = 20.f; }
	return lo * std::pow(hi / lo, v01);
}
// Inverse of tornadoFxDispVal (for typed display strings).
static float tornadoFx01FromDisp(int algo, int slot, float disp) {
	int kind = tornadoFxKind(algo, slot);
	if (kind == 0) return fxClamp01(disp / 100.f);
	if (kind == 2) return fxClamp01((disp / 12.f + 1.f) * 0.5f);
	if (kind == 3) return fxClamp01((24.f - disp) / 19.f);
	float lo, hi;
	if (kind == 1) {
		lo = 10.f; hi = (algo == 6 || algo == 7) ? 4000.f : 2000.f;
		if (algo == 4 || algo == 9) hi = 1500.f;
	} else {
		lo = 0.05f; hi = 10.f;
		if (algo == 2) hi = 20.f;
		if (algo == 10 || algo == 11) { lo = 50.f; hi = 2000.f; }
		if (algo == 15) { lo = 200.f; hi = 3000.f; }
		if (algo == 14 && slot == 0) { lo = 50.f; hi = 2000.f; }
		if (algo == 14 && slot == 1) { lo = 0.05f; hi = 20.f; }
	}
	disp = std::max(disp, lo * 0.1f);
	return fxClamp01(std::log(disp / lo) / std::log(hi / lo));
}
static std::string tornadoFxParamDisplay(int algo, int slot, float v01) {
	int kind = tornadoFxKind(algo, slot);
	float d = tornadoFxDispVal(algo, slot, v01);
	if (kind == 0) return std::string(kTornadoFxParamNames[algo][slot]) + ": " + std::to_string((int) std::round(d)) + "%";
	if (kind == 2) {
		int s = (int) std::round(d);
		return std::string(kTornadoFxParamNames[algo][slot]) + ": " + (s >= 0 ? "+" : "") + std::to_string(s) + " semitones";
	}
	if (kind == 3) return std::string(kTornadoFxParamNames[algo][slot]) + ": " + std::to_string((int) std::round(d)) + " bits";
	if (kind == 1) return std::string(kTornadoFxParamNames[algo][slot]) + ": " + std::to_string((int) std::round(d)) + " ms";
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%.2f", (double) d);
	return std::string(kTornadoFxParamNames[algo][slot]) + ": " + buf + " Hz";
}

struct TornadoDelay {
	std::vector<float> buf;
	int idx = 0;
	void ensure(int n) {
		if (n <= 0) return;
		if ((int) buf.size() != n) { buf.assign((size_t) n, 0.f); idx = 0; }
	}
	void reset() { std::fill(buf.begin(), buf.end(), 0.f); idx = 0; }
	int size() const { return (int) buf.size(); }
	void write(float v) {
		if (buf.empty()) return;
		buf[(size_t) idx] = fxSan(v);
		idx++;
		if (idx >= (int) buf.size()) idx = 0;
	}
	// Interpolated read: delay in samples (1 .. size-1), 1 = newest.
	float read(float delay) const {
		if (buf.empty()) return 0.f;
		int n = (int) buf.size();
		delay = fxClampf(delay, 1.f, (float) (n - 1));
		int i0 = (int) std::floor(delay);
		float frac = delay - (float) i0;
		int p0 = idx - 1 - i0;
		p0 %= n; if (p0 < 0) p0 += n;
		int p1 = p0 - 1; if (p1 < 0) p1 += n;
		return fxSan(buf[(size_t) p0] * (1.f - frac) + buf[(size_t) p1] * frac);
	}
};

struct TornadoSvf {
	float lp = 0.f, bp = 0.f;
	void reset() { lp = bp = 0.f; }
	// Chamberlin bandpass/lowpass; returns bandpass output.
	float processBp(float in, float hz, float q, float sr) {
		float f = 2.f * std::sin(3.14159265358979f * fxClampf(hz, 10.f, sr * 0.45f) / std::max(sr, 1.f));
		float damp = 1.f / std::max(q, 0.1f);
		float low = lp + f * bp;
		float high = in - low - bp;
		float band = bp + f * high + damp * high;
		lp = fxSan(low); bp = fxSan(band);
		return fxClampf(bp, -4.f, 4.f);
	}
};

// One stereo FX unit shared by all 16 programs. Long-lived delay
// buffers are sized once per sample rate; algorithm switches reset
// modulation/filter states (not the buffers) to avoid clicks.
struct TornadoFx {
	TornadoDelay dlyL, dlyR;      // main modulated delay / stereo delay
	TornadoDelay dlyEcho;         // pitch-echo / delay+chorus extra
	TornadoDelay revL[4], revR[4]; // FDN combs
	TornadoDelay pipes[4];        // waveguides / warp pipes
	float sr = 44100.f;
	int curAlgo = -1;
	// Modulation phases (one writer at a time depending on program).
	float phChorus = 0.f, phFlanger = 0.f, phTrem = 0.f, phWarpLfo = 0.f, phCrush = 0.f;
	// Pitch shifter state.
	float psD1 = 0.f, psD1R = 0.f, psOutL = 0.f, psOutR = 0.f;
	// Reverb pre/post filter states.
	float revPreHpL = 0.f, revPreHpR = 0.f, revOutLpL = 0.f, revOutLpR = 0.f;
	float revDampL[4] = {}, revDampR[4] = {};
	// Generic one-poles / followers.
	float lp1 = 0.f, lp2 = 0.f, fol = 0.f, pipeLp[4] = {};
	TornadoSvf formant1, formant2;

	void ensureSr(float newSr) {
		newSr = std::max(newSr, 8000.f);
		if (std::fabs(newSr - sr) > 0.5f || dlyL.buf.empty()) {
			sr = newSr;
			int big = (int) (sr * 2.2f) + 64; // 2.2 s max delay
			dlyL.ensure(big); dlyR.ensure(big); dlyEcho.ensure(big);
			int revN = (int) (sr * 0.6f) + 64;
			for (int i = 0; i < 4; i++) { revL[i].ensure(revN); revR[i].ensure(revN); }
			int pipeN = (int) (sr * 0.5f) + 64;
			for (int i = 0; i < 4; i++) pipes[i].ensure(pipeN);
			resetAll();
		}
	}
	void resetAll() {
		dlyL.reset(); dlyR.reset(); dlyEcho.reset();
		for (int i = 0; i < 4; i++) { revL[i].reset(); revR[i].reset(); pipes[i].reset(); }
		phChorus = phFlanger = phTrem = phWarpLfo = phCrush = 0.f;
		psD1 = psD1R = psOutL = psOutR = 0.f;
		revPreHpL = revPreHpR = revOutLpL = revOutLpR = 0.f;
		for (int i = 0; i < 4; i++) { revDampL[i] = revDampR[i] = 0.f; pipeLp[i] = 0.f; }
		lp1 = lp2 = fol = 0.f;
		formant1.reset(); formant2.reset();
		curAlgo = -1;
	}
	void resetOnAlgoChange(int algo) {
		if (algo != curAlgo) {
			curAlgo = algo;
			phChorus = phFlanger = phTrem = phWarpLfo = phCrush = 0.f;
			psD1 = psD1R = psOutL = psOutR = 0.f;
			revPreHpL = revPreHpR = revOutLpL = revOutLpR = 0.f;
			for (int i = 0; i < 4; i++) { revDampL[i] = revDampR[i] = 0.f; pipeLp[i] = 0.f; }
			lp1 = lp2 = fol = 0.f;
			formant1.reset(); formant2.reset();
		}
	}
	static float tri(float p) {
		p = p - std::floor(p);
		return p < 0.5f ? (4.f * p - 1.f) : (3.f - 4.f * p);
	}
	static float soft(float v) { return std::tanh(fxSan(v) * 1.1f) * 0.9090909f; }

	// Modulated delay (mono input, mono wet out). line is written with in + fb*wet.
	float modDelayMono(TornadoDelay& line, float in, float& phase, float rateHz, float baseSec, float depthSec, float fb) {
		phase += rateHz / sr;
		if (phase >= 1.f) phase -= std::floor(phase);
		float delaySec = baseSec + tri(phase) * depthSec;
		float wet = line.read(delaySec * sr);
		line.write(in + fb * wet);
		return fxSan(wet);
	}

	// Stereo FDN reverb. Returns wet only; caller mixes dry.
	void reverbWet(float inL, float inR, float timeMs, float hp01, float lp01, bool dense, float& outL, float& outR) {
		static const float baseLen[4] = {0.0297f, 0.0319f, 0.0337f, 0.0359f};
		float scaleL = 0.6f + (timeMs / 1000.f) * 3.0f;
		float fbGain = dense ? 0.88f : 0.70f;
		// Highpass early reflections input.
		float hpC = fxClamp01(hp01);
		float hpInL = (inL - revPreHpL) * hpC + inL * (1.f - hpC);
		revPreHpL += (0.02f + 0.98f * (1.f - hpC)) * (inL - revPreHpL);
		float hpInR = (inR - revPreHpR) * hpC + inR * (1.f - hpC);
		revPreHpR += (0.02f + 0.98f * (1.f - hpC)) * (inR - revPreHpR);
		float dampC = 0.08f + 0.9f * fxClamp01(lp01);
		float sumL = 0.f, sumR = 0.f;
		for (int ch = 0; ch < 2; ch++) {
			float in = ch == 0 ? hpInL : hpInR;
			float sc = scaleL * (ch == 0 ? 1.f : 1.07f);
			TornadoDelay* lines = ch == 0 ? revL : revR;
			float* damp = ch == 0 ? revDampL : revDampR;
			float outs[4];
			for (int i = 0; i < 4; i++) {
				float len = baseLen[i] * sc * sr;
				outs[i] = lines[i].read(len);
			}
			// Hadamard feedback matrix (energy preserving).
			float mixIn[4];
			mixIn[0] = (outs[0] + outs[1] + outs[2] + outs[3]) * 0.5f;
			mixIn[1] = (outs[0] - outs[1] + outs[2] - outs[3]) * 0.5f;
			mixIn[2] = (outs[0] + outs[1] - outs[2] - outs[3]) * 0.5f;
			mixIn[3] = (outs[0] - outs[1] - outs[2] + outs[3]) * 0.5f;
			float s = 0.f;
			for (int i = 0; i < 4; i++) {
				s += outs[i];
				damp[i] += dampC * (mixIn[i] - damp[i]);
				float w = in * 0.35f + fbGain * damp[i];
				if (dense) {
					// Extra diffusion: leak a little of every comb into neighbours.
					w += 0.12f * fbGain * (mixIn[(i + 1) % 4] - damp[i]);
				}
				lines[i].write(w * 0.9f);
			}
			if (ch == 0) sumL = s * 0.25f; else sumR = s * 0.25f;
		}
		float outC = 0.05f + 0.95f * fxClamp01(lp01) * fxClamp01(lp01);
		revOutLpL += outC * (sumL - revOutLpL);
		revOutLpR += outC * (sumR - revOutLpR);
		outL = fxSan(revOutLpL);
		outR = fxSan(revOutLpR);
	}

	// Two-tap windowed pitch shifter (per channel offsets shared rate).
	float pitchShiftMono(TornadoDelay& line, float in, float ratio, float fb, float& dState, float& lastOut) {
		float window = fxClampf(sr * 0.045f, 256.f, 8192.f);
		float slide = 1.f - fxClampf(ratio, 0.25f, 4.f);
		dState += slide;
		while (dState > window) dState -= window;
		while (dState < 0.f) dState += window;
		float d2 = dState + window * 0.5f;
		if (d2 > window) d2 -= window;
		auto triWin = [](float d, float w) {
			float x = d / w;
			return x < 0.5f ? (x * 2.f) : ((1.f - x) * 2.f);
		};
		float g1 = triWin(dState, window), g2 = triWin(d2, window);
		float base = 160.f;
		float y = g1 * line.read(base + dState) + g2 * line.read(base + d2);
		line.write(in + fb * lastOut);
		lastOut = fxSan(y);
		return lastOut;
	}

	float pipeProcess(int idx, float in, float hz, float refl01, float lp01) {
		float len = sr / std::max(hz, 10.f);
		len = fxClampf(len, 2.f, (float) pipes[idx].size() - 2.f);
		float y = pipes[idx].read(len);
		float c = 0.05f + 0.95f * fxClamp01(lp01);
		pipeLp[idx] += c * (y - pipeLp[idx]);
		float refl = fxClamp01(refl01) * 0.97f;
		pipes[idx].write(in * 0.55f + refl * pipeLp[idx]);
		return fxSan(y);
	}

	void process(float inL, float inR, int algo, float p1, float p2, float p3, float sampleRate, float& outL, float& outR) {
		ensureSr(sampleRate);
		resetOnAlgoChange(algo);
		inL = fxSan(inL); inR = fxSan(inR);
		p1 = fxClamp01(p1); p2 = fxClamp01(p2); p3 = fxClamp01(p3);
		float wetL = 0.f, wetR = 0.f, dryL = inL, dryR = inR;
		switch (algo) {
			case 0: { // Chorus+Reverb
				float rate = tornadoFxDispVal(0, 1, p2);
				float wL = modDelayMono(dlyL, inL, phChorus, rate, 0.018f, 0.004f, 0.25f);
				float wR = modDelayMono(dlyR, inR, phChorus, rate, 0.019f, 0.004f, 0.25f);
				float revL = 0.f, revR = 0.f;
				reverbWet(inL, inR, 900.f, 0.15f, 0.8f, false, revL, revR);
				wetL = wL * p3 + revL * p1; wetR = wR * p3 + revR * p1;
				dryL = inL * (1.f - p3 * 0.5f); dryR = inR * (1.f - p3 * 0.5f);
				break;
			}
			case 1: { // Flanger+Reverb
				float rate = tornadoFxDispVal(1, 1, p2);
				float wL = modDelayMono(dlyL, inL, phFlanger, rate, 0.003f, 0.002f, 0.55f);
				float wR = modDelayMono(dlyR, inR, phFlanger, rate, 0.0032f, 0.002f, 0.55f);
				float revL = 0.f, revR = 0.f;
				reverbWet(inL, inR, 900.f, 0.15f, 0.8f, false, revL, revR);
				wetL = wL * p3 + revL * p1; wetR = wR * p3 + revR * p1;
				dryL = inL * (1.f - p3 * 0.5f); dryR = inR * (1.f - p3 * 0.5f);
				break;
			}
			case 2: { // Tremolo+Reverb
				float rate = tornadoFxDispVal(2, 1, p2);
				phTrem += rate / sr;
				if (phTrem >= 1.f) phTrem -= std::floor(phTrem);
				float g = 1.f - p3 * (0.5f + 0.5f * std::sin(phTrem * 6.2831853f));
				float revL = 0.f, revR = 0.f;
				reverbWet(inL * g, inR * g, 900.f, 0.15f, 0.8f, false, revL, revR);
				wetL = revL * p1; wetR = revR * p1;
				dryL = inL * g; dryR = inR * g;
				break;
			}
			case 3: { // Pitch Shift (P1 semitones, P2 builder mix, P3 builder feedback)
				float semi = tornadoFxDispVal(3, 0, p1);
				float ratio = std::pow(2.f, semi / 12.f);
				float fb = p3 * 0.5f;
				float sL = pitchShiftMono(dlyL, inL, ratio, fb, psD1, psOutL);
				// Right channel shares the slide state via its own offset phase.
				float sR = pitchShiftMono(dlyR, inR, ratio, fb, psD1R, psOutR);
				wetL = sL; wetR = sR;
				dryL = inL * (1.f - p2); dryR = inR * (1.f - p2);
				wetL *= p2; wetR *= p2;
				// At mix 0 the shifter still runs above (inaudible but state alive).
				if (p2 <= 0.001f) { wetL = sL * 0.f; wetR = sR * 0.f; }
				break;
			}
			case 4: { // Pitch Echo
				float semi = tornadoFxDispVal(4, 0, p1);
				float ratio = std::pow(2.f, semi / 12.f);
				float timeMs = tornadoFxDispVal(4, 1, p2);
				float sL = pitchShiftMono(dlyL, inL, ratio, 0.f, psD1, psOutL);
				float sR = pitchShiftMono(dlyR, inR, ratio, 0.f, psD1R, psOutR);
				float len = (timeMs / 1000.f) * sr;
				float dL = dlyEcho.read(len);
				float fb = p3 * 0.9f;
				dlyEcho.write(sL * 0.8f + fb * dL);
				(void) sR;
				wetL = dL; wetR = dL;
				dryL = inL * 0.7f; dryR = inR * 0.7f;
				break;
			}
			case 5: { // Test (no FX): transparent pass-through by design.
				wetL = wetR = 0.f; dryL = inL; dryR = inR;
				break;
			}
			case 6: case 7: { // Reverb 1 Open / Reverb 2 Dense
				float timeMs = tornadoFxDispVal(algo, 0, p1);
				float revL = 0.f, revR = 0.f;
				reverbWet(inL, inR, timeMs, p2, p3, algo == 7, revL, revR);
				wetL = revL; wetR = revR;
				dryL = inL * 0.85f; dryR = inR * 0.85f;
				break;
			}
			case 8: { // Stereo Delay (cross-feedback pingpong)
				float tL = tornadoFxDispVal(8, 0, p1) / 1000.f * sr;
				float tR = tornadoFxDispVal(8, 1, p2) / 1000.f * sr;
				float pp = p3;
				float outDL = dlyL.read(tL);
				float outDR = dlyR.read(tR);
				dlyL.write(inL * 0.8f + pp * 0.7f * outDR + 0.35f * outDL);
				dlyR.write(inR * 0.8f + pp * 0.7f * outDL + 0.35f * outDR);
				wetL = outDL; wetR = outDR;
				dryL = inL * 0.6f; dryR = inR * 0.6f;
				break;
			}
			case 9: { // Delay+Chorus
				float tSec = tornadoFxDispVal(9, 0, p1) / 1000.f;
				float dL = dlyL.read(tSec * sr);
				dlyL.write(inL * 0.8f + 0.3f * dL);
				float dR = dlyR.read(tSec * sr * 1.05f);
				dlyR.write(inR * 0.8f + 0.3f * dR);
				float cL = modDelayMono(dlyEcho, inL, phChorus, 0.7f, 0.016f, 0.003f, 0.2f);
				wetL = dL * p2 + cL * p3; wetR = dR * p2 + cL * p3;
				dryL = inL * (1.f - p2 * 0.4f); dryR = inR * (1.f - p2 * 0.4f);
				break;
			}
			case 10: { // Wave Guide 1
				float hz = tornadoFxDispVal(10, 0, p1);
				float wL = pipeProcess(0, inL, hz, p2, p3);
				float wR = pipeProcess(1, inR, hz * 1.003f, p2, p3);
				wetL = wL; wetR = wR;
				dryL = inL * 0.35f; dryR = inR * 0.35f;
				break;
			}
			case 11: { // Wave Guide 2
				float hzA = tornadoFxDispVal(11, 0, p1);
				float hzB = tornadoFxDispVal(11, 1, p2);
				float wL = pipeProcess(0, inL, hzA, p3, 0.8f);
				float wR = pipeProcess(1, inR, hzB, p3, 0.8f);
				wetL = wL; wetR = wR;
				dryL = inL * 0.35f; dryR = inR * 0.35f;
				break;
			}
			case 12: { // Bit Crusher (P1 bits inverted 24..5, P2 quant mix, P3 crushed+chorus mix)
				int bits = (int) std::round(tornadoFxDispVal(12, 0, p1));
				bits = bits < 2 ? 2 : (bits > 24 ? 24 : bits);
				float steps = std::pow(2.f, (float) (bits - 1));
				float qL = std::round(fxClampf(inL, -1.f, 1.f) * steps) / steps;
				float qR = std::round(fxClampf(inR, -1.f, 1.f) * steps) / steps;
				float crL = (inL * (1.f - p2) + qL * p2);
				float crR = (inR * (1.f - p2) + qR * p2);
				phCrush += 0.8f / sr;
				if (phCrush >= 1.f) phCrush -= std::floor(phCrush);
				float chorusW = modDelayMono(dlyL, crL, phCrush, 0.8f, 0.014f, 0.0025f, 0.2f);
				float chorusWR = modDelayMono(dlyR, crR, phCrush, 0.8f, 0.015f, 0.0025f, 0.2f);
				wetL = chorusW * p3; wetR = chorusWR * p3;
				dryL = crL * (1.f - p3 * 0.4f); dryR = crR * (1.f - p3 * 0.4f);
				break;
			}
			case 13: { // Warp Tracker: pitch-shifted copy, vibrato depth tracks input level.
				float semi = tornadoFxDispVal(13, 0, p1);
				float cF = std::exp(-1.f / (0.05f * sr));
				float lev = std::max(std::fabs(inL), std::fabs(inR));
				fol += (1.f - cF) * (lev - fol);
				fol = fxClamp01(fol);
				float wob = std::sin(phWarpLfo * 6.2831853f) * fol * 1.0f;
				phWarpLfo += (0.4f + fol * 3.f) / sr;
				if (phWarpLfo >= 1.f) phWarpLfo -= std::floor(phWarpLfo);
				float ratio = std::pow(2.f, (semi + wob) / 12.f);
				float sL = pitchShiftMono(dlyL, inL, ratio, 0.15f, psD1, psOutL);
				float sR = pitchShiftMono(dlyR, inR, ratio, 0.15f, psD1R, psOutR);
				float chorusW = modDelayMono(dlyEcho, sL, phChorus, 1.1f, 0.013f, 0.002f, 0.15f);
				wetL = sL * p2 + chorusW * p3 * 0.6f;
				wetR = sR * p2 + chorusW * p3 * 0.6f;
				dryL = inL * (1.f - p2 * 0.5f); dryR = inR * (1.f - p2 * 0.5f);
				break;
			}
			case 14: { // Warp 2: quad waveguide pipes, LFO warps pitch/reflection.
				float baseHz = tornadoFxDispVal(14, 0, p1);
				float rate = tornadoFxDispVal(14, 1, p2);
				phWarpLfo += rate / sr;
				if (phWarpLfo >= 1.f) phWarpLfo -= std::floor(phWarpLfo);
				float warp = (tri(phWarpLfo) * p3);
				static const float mults[4] = {1.f, 1.5f, 2.02f, 3.01f};
				float sum = 0.f;
				for (int i = 0; i < 4; i++) {
					float hz = baseHz * mults[i] * std::pow(2.f, warp * 0.25f * (i % 2 ? 1.f : -1.f));
					float refl = 0.55f + 0.4f * fxClamp01(p3 + 0.5f * tri(phWarpLfo) * 0.5f);
					float inp = (i % 2 == 0) ? inL : inR;
					sum += pipeProcess(i, inp, hz, refl, 0.75f);
				}
				wetL = sum * 0.3f; wetR = sum * 0.3f;
				dryL = inL * 0.35f; dryR = inR * 0.35f;
				break;
			}
			case 15: { // Formant Voxer
				float f1 = tornadoFxDispVal(15, 0, p1);
				float f2 = tornadoFxDispVal(15, 1, p2);
				float mono = (inL + inR) * 0.5f;
				float b1 = formant1.processBp(mono, f1, 9.f, sr);
				float b2 = formant2.processBp(mono, f2, 9.f, sr);
				float reso = (b1 + b2) * 0.7f;
				float revL = 0.f, revR = 0.f;
				reverbWet(reso, reso, 700.f, 0.1f, 0.85f, false, revL, revR);
				wetL = reso * 0.8f + revL * p3; wetR = reso * 0.8f + revR * p3;
				dryL = inL * 0.4f; dryR = inR * 0.4f;
				break;
			}
			default: { wetL = wetR = 0.f; dryL = inL; dryR = inR; break; }
		}
		if (algo == 5) { outL = soft(inL); outR = soft(inR); return; }
		outL = soft(dryL + wetL) * (wetL == 0.f && dryL == 0.f ? 0.f : 1.f);
		outR = soft(dryR + wetR) * (wetR == 0.f && dryR == 0.f ? 0.f : 1.f);
	}
};
