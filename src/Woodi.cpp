// Woodi.cpp - a Solina-style string ensemble for the MPC, by BIG1990 (original design, not an emulation).
//
// SPDX-License-Identifier: MIT
//
// Voices: one divide-down phase per note (16' saw); the 8' and 4' waves are locked to it by doubling the phase, like the
//         top-octave dividers of the old string machines.  Six sections (Contrabass, Cello, Viola, Violin, Trumpet, Horn),
//         each summed from all notes into one bus (paraphonic), then through its own low-pass, level and pan.
// Envelopes: Strings, Bass and Brass groups each have an attack and a release.
// Master: Age (drift, hiss, dulling) -> three-tap Ensemble -> Flavour (radio / phone / tape) -> EQ, phaser, chorus, delay,
//         reverb -> lookahead limiter.
//
// Everything on the audio thread is allocation free.

#include <cstring>
#include <cstdint>
#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/adsr.h"
#include "dsp/smoother.h"
#include "dsp/midi_cc.h"
#include "dsp/biquad.h"
#include "big_limiter.h"
#include "fx_chain.h"

using namespace mpc::dsp;

namespace {

constexpr int kPresetCC = 3;
constexpr int kSections = 6;

// 2-pole TPT low-pass.
class Lp2
{
public:
    void reset() { ic1_ = ic2_ = 0.0f; }
    void set(float hz, float res01, float sr)
    {
        hz = clamp(hz, 20.0f, sr * 0.45f);
        const float g = std::tan(kPi * hz / sr);
        k_ = 1.0f / (0.6f + clamp(res01, 0.0f, 1.0f) * 6.0f);
        a1_ = 1.0f / (1.0f + g * (g + k_)); a2_ = g * a1_; a3_ = g * a2_;
    }
    float process(float x)
    {
        const float v3 = x - ic2_;
        const float v1 = a1_ * ic1_ + a2_ * v3;
        const float v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = flushDenormal(2.0f * v1 - ic1_); ic2_ = flushDenormal(2.0f * v2 - ic2_);
        return v2;
    }
private:
    float ic1_ = 0, ic2_ = 0, a1_ = 0.1f, a2_ = 0.1f, a3_ = 0.01f, k_ = 1.0f;
};

inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float sawW(float ph, float dt) { return 2.0f * ph - 1.0f - blep(ph, dt); }
inline float pulseW(float ph, float dt, float pw)
{
    float t2 = ph - pw; if (t2 < 0.0f) t2 += 1.0f;
    float y = (ph < pw ? 1.0f : -1.0f) + blep(ph, dt) - blep(t2, dt);
    return y - (2.0f * pw - 1.0f);
}
inline float frac(float x) { return x - std::floor(x); }

// Three-tap modulated delay (BBD-like), mono in, stereo out.
class Ensemble
{
public:
    static constexpr int N = 2048;   // 46 ms at 44.1 kHz
    void reset() { std::memset(buf_, 0, sizeof(buf_)); w_ = 0; ps_ = 0.0f; pf_ = 0.31f; }
    void process(float in, float& outL, float& outR, float sr, int mode, float slowHz, float slowDepth, float fastHz,
                 float fastDepth, float width)
    {
        const float ms = sr * 0.001f;
        const float base = (mode == 2 ? 8.0f : 6.0f) * ms;
        const float dS = slowDepth * (mode == 2 ? 3.2f : 2.4f) * ms, dF = fastDepth * (mode == 2 ? 0.55f : 0.4f) * ms;
        ps_ = frac(ps_ + slowHz / sr); pf_ = frac(pf_ + fastHz * (mode == 2 ? 0.85f : 1.0f) / sr);
        buf_[w_] = in;
        float l = 0.0f, r = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            const float o = (float)k * (1.0f / 3.0f);
            const float d = base + dS * std::sin(2.0f * kPi * (ps_ + o)) + dF * std::sin(2.0f * kPi * (pf_ + o));
            float rp = (float)w_ - d; while (rp < 0.0f) rp += (float)N;
            const int i0 = (int)rp; const float f = rp - (float)i0;
            const float a = buf_[i0 & (N - 1)], b = buf_[(i0 + 1) & (N - 1)];
            const float y = a + (b - a) * f;
            const float pan = ((float)k - 1.0f) * width;                     // -w, 0, +w
            const float ang = (pan + 1.0f) * 0.25f * kPi;
            l += y * std::cos(ang); r += y * std::sin(ang);
        }
        w_ = (w_ + 1) & (N - 1);
        outL = l * 0.62f; outR = r * 0.62f;
    }
private:
    float buf_[N] = {0}; int w_ = 0; float ps_ = 0.0f, pf_ = 0.31f;
};

constexpr float kSecHz[kSections] = {420.0f, 1000.0f, 2000.0f, 3800.0f, 2800.0f, 1300.0f};
const char* const kSecId[kSections]   = {"bass", "cello", "viola", "violin", "trumpet", "horn"};
const char* const kSecName[kSections] = {"Contrabass", "Cello", "Viola", "Violin", "Trumpet", "Horn"};

} // namespace

class Woodi : public mpc::Plugin
{
public:
    enum Params
    {
        kVolume,
        kVol0, kVol1, kVol2, kVol3, kVol4, kVol5,
        kTone0, kTone1, kTone2, kTone3, kTone4, kTone5,
        kPan0, kPan1, kPan2, kPan3, kPan4, kPan5,
        kFormant, kFilter, kReso, kAge,
        kStrAtk, kStrRel, kBassAtk, kBassRel, kBrsAtk, kBrsRel,
        kKeys, kSplit, kTune,
        kVibRate, kVibDepth, kVibDelay,
        kEnsMode, kEnsMix, kEnsSlowRate, kEnsSlowDepth, kEnsFastRate, kEnsFastDepth, kEnsWidth,
        kVelSens, kBend,
        kEqOn, kEqLow, kEqMid, kEqHigh,
        kPhOn, kPhRate, kPhDepth, kPhMix,
        kChOn, kChSpeed, kChDepth, kChMix,
        kDlOn, kDlTime, kDlFb, kDlMix,
        kRvOn, kRvType, kRvDecay, kRvMix,
        kFlavMode, kFlavAmt,
        kNumParams
    };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Woodi";
        i.vendor = "BIG1990";
        i.uniqueId = MPC_FOURCC('B', 'W', 'o', 'D');   // must match "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        return i;
    }

    Woodi() : mpc::Plugin(makeInfo())
    {
        for (int i = 0; i < kNumVoices; ++i) voices_[i].rng = 0x9E3779B9u * (uint32_t)(i + 1);
        using namespace mpc;
        addParam(floatParam("vol", "Volume", -40.0f, 24.0f, -3.0f, "dB", 1));
        static const float defVol[kSections] = {0, 0, 0, 80, 0, 0};
        for (int s = 0; s < kSections; ++s)
            addParam(floatParam((std::string(kSecId[s]) + "_vol").c_str(), (std::string(kSecName[s]) + " Level").c_str(), 0.0f, 100.0f, defVol[s], "%", 0));
        for (int s = 0; s < kSections; ++s)
            addParam(floatParam((std::string(kSecId[s]) + "_tone").c_str(), (std::string(kSecName[s]) + " Tone").c_str(), 0.0f, 100.0f, 50.0f, "%", 0));
        for (int s = 0; s < kSections; ++s)
            addParam(floatParam((std::string(kSecId[s]) + "_pan").c_str(), (std::string(kSecName[s]) + " Pan").c_str(), -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam("formant", "Formant", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(logParam  ("filter",  "Filter",  200.0f, 20000.0f, 14000.0f, "Hz", 0));
        addParam(floatParam("reso",    "Resonance", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam("age",     "Age", 0.0f, 100.0f, 20.0f, "%", 0));
        addParam(logParam  ("stratk",  "Strings Attack",  2.0f, 4000.0f, 40.0f, "ms", 0));
        addParam(logParam  ("strrel",  "Strings Release", 5.0f, 5000.0f, 350.0f, "ms", 0));
        addParam(logParam  ("bassatk", "Bass Attack",  2.0f, 4000.0f, 15.0f, "ms", 0));
        addParam(logParam  ("bassrel", "Bass Release", 5.0f, 5000.0f, 200.0f, "ms", 0));
        addParam(logParam  ("brsatk",  "Brass Attack",  2.0f, 4000.0f, 20.0f, "ms", 0));
        addParam(logParam  ("brsrel",  "Brass Release", 5.0f, 5000.0f, 150.0f, "ms", 0));
        addParam(choiceParam("keys",   "Keys", {"Layer", "Split"}, 0));
        addParam(intParam  ("split",   "Split Point", 36, 84, 55, ""));
        addParam(floatParam("tune",    "Tune", -100.0f, 100.0f, 0.0f, "ct", 0));
        addParam(logParam  ("vibrate", "Vibrato Rate", 0.5f, 10.0f, 5.5f, "Hz", 1));
        addParam(floatParam("vibdep",  "Vibrato Depth", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam("vibdly",  "Vibrato Delay", 0.0f, 2000.0f, 300.0f, "ms", 0));
        addParam(choiceParam("ensmode","Ensemble", {"Off", "Mk 1", "Mk 2"}, 1));
        addParam(floatParam("ensmix",  "Ensemble Mix", 0.0f, 100.0f, 70.0f, "%", 0));
        addParam(logParam  ("ensslowr","Ens Slow Rate", 0.1f, 2.0f, 0.55f, "Hz", 2));
        addParam(floatParam("ensslowd","Ens Slow Depth", 0.0f, 100.0f, 60.0f, "%", 0));
        addParam(logParam  ("ensfastr","Ens Fast Rate", 2.0f, 12.0f, 6.2f, "Hz", 1));
        addParam(floatParam("ensfastd","Ens Fast Depth", 0.0f, 100.0f, 35.0f, "%", 0));
        addParam(floatParam("enswid",  "Ens Width", 0.0f, 100.0f, 80.0f, "%", 0));
        addParam(floatParam("velsens", "Velocity", 0.0f, 100.0f, 25.0f, "%", 0));
        addParam(intParam  ("bend",    "Bend Range", 0, 12, 2, "st"));
        addParam(boolParam ("eqon",    "EQ On", false));
        addParam(floatParam("eqlow",   "EQ Low",  -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam(floatParam("eqmid",   "EQ Mid",  -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam(floatParam("eqhigh",  "EQ High", -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam(boolParam ("phon",    "Phaser On", false));
        addParam(logParam  ("phrate",  "Phaser Rate", 0.05f, 5.0f, 0.35f, "Hz", 2));
        addParam(floatParam("phdep",   "Phaser Depth", 0.0f, 100.0f, 70.0f, "%", 0));
        addParam(floatParam("phmix",   "Phaser Mix", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(boolParam ("chon",    "Chorus On", false));
        addParam(logParam  ("chspd",   "Chorus Speed", 0.1f, 5.0f, 0.6f, "Hz", 2));
        addParam(floatParam("chdep",   "Chorus Depth", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam("chmix",   "Chorus Mix", 0.0f, 100.0f, 40.0f, "%", 0));
        addParam(boolParam ("dlon",    "Delay On", false));
        addParam(logParam  ("dltime",  "Delay Time", 20.0f, 1500.0f, 380.0f, "ms", 0));
        addParam(floatParam("dlfb",    "Delay Feedback", 0.0f, 90.0f, 35.0f, "%", 0));
        addParam(floatParam("dlmix",   "Delay Mix", 0.0f, 100.0f, 25.0f, "%", 0));
        addParam(boolParam ("rvon",    "Reverb On", false));
        addParam(choiceParam("rvtype", "Reverb Type", {"Room", "Hall", "Plate", "Shimmer"}, 2));
        addParam(logParam  ("rvdec",   "Reverb Decay", 0.3f, 8.0f, 2.2f, "s", 1));
        addParam(floatParam("rvmix",   "Reverb Mix", 0.0f, 100.0f, 25.0f, "%", 0));
        addParam(choiceParam("flavmode","Flavour", {"Off", "Radio", "Phone", "Tape"}, 0));
        addParam(floatParam("flavamt", "Flavour Amount", 0.0f, 100.0f, 50.0f, "%", 0));

        if (numParams() != kNumParams) mpc::log("Woodi: parameter count mismatch (%d vs %d)", numParams(), (int)kNumParams);

        auto program = [this](const char* name, std::initializer_list<std::pair<int, float>> overrides)
        {
            std::vector<float> v((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
            for (const auto& o : overrides) v[(size_t)o.first] = o.second;
            addProgram(name, std::move(v));
        };
#include "presets.inc"
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = (float)sampleRate;
        fx_.prepare(sampleRate);
        lim_.prepare(sampleRate, 0.84f);
        chordA_ = 1.0f - std::exp(-1.0f / (0.06f * (float)sampleRate)); chordG_ = 1.0f;
        for (auto& v : voices_) { v.eB.setSampleRate(sampleRate); v.eS.setSampleRate(sampleRate); v.eH.setSampleRate(sampleRate); }
        controllers_.prepare(sampleRate, 10.0f);
        volume_.setTime(10.0f, sampleRate); volume_.snap(dbToGain(get(kVolume)));
        reset();
    }

    void reset() override
    {
        fx_.reset(); lim_.reset(); ens_.reset(); chordG_ = 1.0f;
        for (auto& v : voices_) { v.eB.reset(); v.eS.reset(); v.eH.reset(); v.note = -1; v.held = v.sustained = false; }
        for (int s = 0; s < kSections; ++s) { sec_[s].reset(); secG_[s] = 0.0f; }
        for (int c = 0; c < 2; ++c) { gl_[c].reset(); }
        flav_[0].reset(); flav_[1].reset(); flav2_[0].reset(); flav2_[1].reset();
        flavKey_[0] = -1.0f;
        controllers_.reset(); sustainDown_ = false; vibPh_ = 0.0f; vibFade_ = 0.0f; counter_ = 0;
        volume_.snap(dbToGain(get(kVolume)));
    }

    // output level trim so this plugin sits level with the rest of the BIG1990 set (-0.6 dB)

    float levelTrim() const override { return 0.93325f; }

    void process(mpc::ProcessContext& ctx) override
    {
        float* L = ctx.outputs[0];
        float* R = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        std::memset(L, 0, sizeof(float) * (size_t)ctx.numFrames);
        if (R != L) std::memset(R, 0, sizeof(float) * (size_t)ctx.numFrames);
        int pos = 0;
        for (int e = 0; e < ctx.numMidiEvents; ++e)
        {
            const mpc::MidiEvent& ev = ctx.midi[e];
            if (ev.sampleOffset > pos) { render(L, R, pos, ev.sampleOffset); pos = ev.sampleOffset; }
            handleMidi(ev);
        }
        render(L, R, pos, ctx.numFrames);
        if (R == L) return;

        // Master section: Age hiss -> Ensemble -> Flavour.
        const float age = get(kAge) * 0.01f;
        const int emode = getInt(kEnsMode);
        const float emix = get(kEnsMix) * 0.01f;
        const float slowHz = get(kEnsSlowRate), slowD = get(kEnsSlowDepth) * 0.01f;
        const float fastHz = get(kEnsFastRate), fastD = get(kEnsFastDepth) * 0.01f, wid = get(kEnsWidth) * 0.01f;
        const float hiss = age * age * 0.0035f;
        updateFlavour();
        const int fm = getInt(kFlavMode); const float fa = get(kFlavAmt) * 0.01f;
        for (int i = 0; i < ctx.numFrames; ++i)
        {
            float l = L[i], r = R[i];
            if (hiss > 0.0f) { l += hiss * noise(); r += hiss * noise(); }
            if (emode > 0)
            {
                float el, er;
                ens_.process(0.5f * (l + r), el, er, sr_, emode, slowHz, slowD, fastHz, fastD, wid);
                l = l * (1.0f - 0.5f * emix) + el * emix * 1.25f;
                r = r * (1.0f - 0.5f * emix) + er * emix * 1.25f;
            }
            if (fm > 0)
            {
                float wl = flav2_[0].process(flav_[0].process(l)), wr = flav2_[1].process(flav_[1].process(r));
                if (fm == 3) { wl = softclip(wl * 1.4f) * 0.8f; wr = softclip(wr * 1.4f) * 0.8f; }
                else { wl = softclip(wl * 1.8f) * 0.7f; wr = softclip(wr * 1.8f) * 0.7f; }
                const float fh = fa * (fm == 3 ? 0.0012f : 0.0025f);
                l = lerp(l, wl * (fm == 3 ? 1.0f : 1.5f) + fh * noise(), fa);
                r = lerp(r, wr * (fm == 3 ? 1.0f : 1.5f) + fh * noise(), fa);
            }
            L[i] = l; R[i] = r;
        }

        // Chord compensation, volume, limiter.
        int sounding = 0; for (const auto& v : voices_) if (v.active()) ++sounding;
        const float chordT = 1.0f / std::sqrt(1.0f + 0.16f * (float)std::max(0, sounding - 1));
        for (int i = 0; i < ctx.numFrames; ++i)
        {
            chordG_ += (chordT - chordG_) * chordA_;
            const float g = volume_.process() * chordG_;
            float l = L[i] * g, r = R[i] * g;
            lim_.process(l, r);
            L[i] = big::safeOut(l); R[i] = big::safeOut(r);
        }
        fx_.process(L, R, ctx.numFrames, ctx.transport.bpm, readFx());
    }

    void handleMidi(const mpc::MidiEvent& ev)
    {
        if (ev.isNoteOn()) noteOn(ev.note(), ev.velocity());
        else if (ev.isNoteOff()) noteOff(ev.note());
        else if (ev.isProgramChange()) selectProgram(ev.data[1]);
        else if (ev.isAllNotesOff()) panic();
        else if (ev.isController() && ev.controller() == kPresetCC) selectProgram(ev.controllerValue());
        else if (ev.isController() && ev.controller() == cc::Sustain)
        {
            controllers_.handle(ev);
            sustainDown_ = ev.controllerValue() >= 64;
            if (!sustainDown_) for (auto& v : voices_) if (v.sustained) { v.sustained = false; releaseVoice(v); }
        }
        else if (ev.isPitchBend()) bendSemis_ = (float)ev.pitchBend() / 8192.0f * (float)getInt(kBend);
        else controllers_.handle(ev);
    }

    void selectProgram(int index)
    {
        if (index < 0 || index >= (int)programs_.size()) return;
        currentProgram_ = index;
        const mpc::Program& p = programs_[(size_t)index];
        for (int k = 0; k < numParams() && k < (int)p.plainValues.size(); ++k) set(k, p.plainValues[(size_t)k]);
    }

private:
    static constexpr int kNumVoices = 16;
    static constexpr int kChunk = 32;

    struct Voice
    {
        ADSR eB, eS, eH;
        int note = -1; float vel = 1.0f, ph = 0.0f, drift = 0.0f, driftT = 0.0f, mul = 1.0f;
        bool held = false, sustained = false; uint32_t order = 0, rng = 1;
        bool active() const { return eB.isActive() || eS.isActive() || eH.isActive(); }
        float level() const { return eB.level() + eS.level() + eH.level(); }
    };

    float noise() { nz_ = nz_ * 1664525u + 1013904223u; return (float)(int32_t)nz_ * (1.0f / 2147483648.0f); }
    static float softclip(float x) { return x / (1.0f + std::fabs(x)); }

    void releaseVoice(Voice& v) { v.eB.noteOff(); v.eS.noteOff(); v.eH.noteOff(); }
    void panic() { for (auto& v : voices_) { releaseVoice(v); v.held = v.sustained = false; } sustainDown_ = false; }

    void noteOn(int note, int vel)
    {
        Voice* pick = nullptr;
        for (auto& v : voices_) if (v.note == note && v.active()) { pick = &v; break; }
        if (!pick) for (auto& v : voices_) if (!v.active()) { pick = &v; break; }
        if (!pick)
        {
            float best = 1.0e9f;
            for (auto& v : voices_)
            {
                const float sc = v.level() + (v.held ? 3.0f : 0.0f) + (float)v.order * 1.0e-6f;
                if (sc < best) { best = sc; pick = &v; }
            }
        }
        if (!anyHeld()) vibFade_ = 0.0f;
        Voice& v = *pick;
        const bool fresh = !v.active();
        v.note = note; v.vel = lerp(1.0f, (float)vel / 127.0f, get(kVelSens) * 0.01f);
        v.held = true; v.sustained = false; v.order = ++counter_;
        if (fresh) { v.ph = 0.0f; v.drift = 0.0f; }
        v.eB.noteOn(); v.eS.noteOn(); v.eH.noteOn();
    }

    bool anyHeld() const { for (const auto& v : voices_) if (v.held) return true; return false; }

    void noteOff(int note)
    {
        for (auto& v : voices_)
            if (v.note == note && v.held)
            {
                v.held = false;
                if (sustainDown_) v.sustained = true; else releaseVoice(v);
            }
    }

    void render(float* L, float* R, int start, int end)
    {
        const bool split = getInt(kKeys) == 1;
        const int splitNote = getInt(kSplit);
        const float age = get(kAge) * 0.01f;
        const float tuneR = centsToRatio(get(kTune));
        for (int p = start; p < end; p += kChunk)
        {
            const int n = std::min(kChunk, end - p);
            // ---- control rate ----
            ADSR::Stage dummy; (void)dummy;
            for (auto& v : voices_) { v.eS.set(get(kStrAtk), 1.0f, 1.0f, get(kStrRel)); v.eB.set(get(kBassAtk), 1.0f, 1.0f, get(kBassRel)); v.eH.set(get(kBrsAtk), 1.0f, 1.0f, get(kBrsRel)); }
            const float whl = controllers_.modWheel();
            const float vibD = clamp(get(kVibDepth) * 0.01f + whl * 0.4f, 0.0f, 1.0f);
            const float fadeInc = (float)n / std::max(1.0f, get(kVibDelay) * 0.001f * sr_);
            vibFade_ = std::min(1.0f, vibFade_ + fadeInc);
            vibPh_ = frac(vibPh_ + get(kVibRate) * (float)n / sr_);
            const float vibCt = std::sin(2.0f * kPi * vibPh_) * vibD * 35.0f * vibFade_;
            const float bendR = semitonesToRatio(bendSemis_ + controllers_.pitchBend() * 0.0f);
            const float formant = std::pow(2.0f, (get(kFormant) - 50.0f) * 0.02f);
            const float ageDull = 1.0f - 0.55f * age;
            float secVol[kSections], secPanL[kSections], secPanR[kSections];
            for (int s = 0; s < kSections; ++s)
            {
                const float tone = std::pow(2.0f, (get(kTone0 + s) - 50.0f) * 0.04f);
                const float hz = clamp(kSecHz[s] * tone * formant * ageDull, 60.0f, 16000.0f);
                sec_[s].set(hz, 0.05f, sr_);
                secVol[s] = get(kVol0 + s) * 0.01f; secVol[s] *= secVol[s];     // audio-ish taper
                const float pan = get(kPan0 + s) * 0.01f, ang = (pan + 1.0f) * 0.25f * kPi;
                secPanL[s] = std::cos(ang) * 1.4142f; secPanR[s] = std::sin(ang) * 1.4142f;
            }
            gl_[0].set(clamp(get(kFilter) * ageDull, 200.0f, 20000.0f), get(kReso) * 0.01f, sr_);
            gl_[1].set(clamp(get(kFilter) * ageDull, 200.0f, 20000.0f), get(kReso) * 0.01f, sr_);
            bool lowOn[kSections], on[kSections];
            for (int s = 0; s < kSections; ++s) on[s] = secVol[s] > 0.0001f || secG_[s] > 0.0001f;
            (void)lowOn;

            struct Act { Voice* v; float dt; bool bassOk, upOk; };
            Act act[kNumVoices]; int na = 0;
            for (auto& v : voices_)
            {
                if (!v.active()) continue;
                v.driftT = v.driftT + (((float)(int32_t)(v.rng = v.rng * 1664525u + 1013904223u) * (1.0f / 2147483648.0f)) - v.driftT) * 0.01f;
                v.drift += (v.driftT - v.drift) * 0.05f;
                const float ct = vibCt + v.drift * age * 14.0f;
                const float f = midiToHz((float)v.note) * tuneR * bendR * centsToRatio(ct);
                const bool lowKey = v.note < splitNote;
                act[na++] = Act{&v, f * 0.5f / sr_, !split || lowKey, !split || !lowKey};
            }
            // ---- audio rate ----
            for (int i = 0; i < n; ++i)
            {
                controllers_.tick();
                float bus[kSections] = {0, 0, 0, 0, 0, 0};
                for (int a = 0; a < na; ++a)
                {
                    Voice& v = *act[a].v;
                    const float dt = act[a].dt, dt8 = dt * 2.0f, dt4 = dt * 4.0f;
                    const float ph = v.ph, p8 = frac(ph * 2.0f), p4 = frac(ph * 4.0f);
                    const float eb = v.eB.process() * v.vel, es = v.eS.process() * v.vel, eh = v.eH.process() * v.vel;
                    if (act[a].bassOk)
                    {
                        if (on[0]) bus[0] += sawW(ph, dt) * eb;
                        if (on[1]) bus[1] += sawW(p8, dt8) * eb;
                    }
                    if (act[a].upOk)
                    {
                        if (on[2]) bus[2] += pulseW(p8, dt8, 0.25f) * es;
                        if (on[3]) bus[3] += sawW(p4, dt4) * es;
                        if (on[4]) bus[4] += pulseW(p4, dt4, 0.33f) * eh;
                        if (on[5]) bus[5] += pulseW(p8, dt8, 0.5f) * eh;
                    }
                    v.ph = frac(ph + dt);
                }
                float l = 0.0f, r = 0.0f;
                for (int s = 0; s < kSections; ++s)
                {
                    secG_[s] += (secVol[s] - secG_[s]) * 0.01f;
                    if (!on[s]) continue;
                    const float y = sec_[s].process(bus[s]) * secG_[s] * 0.30f;
                    l += y * secPanL[s]; r += y * secPanR[s];
                }
                L[p + i] += gl_[0].process(l); R[p + i] += gl_[1].process(r);
            }
        }
    }

    void updateFlavour()
    {
        const int m = getInt(kFlavMode);
        if (m == 0) return;
        if ((float)m == flavKey_[0]) return;
        flavKey_[0] = (float)m;
        float hp = 350, lp = 4500, q = 0.9f;
        if (m == 2) { hp = 520; lp = 3000; q = 1.4f; }
        if (m == 3) { hp = 50; lp = 7500; q = 0.7f; }
        const BiquadCoeffs h = BiquadCoeffs::highpass(sr_, hp, 0.7071f), l = BiquadCoeffs::lowpass(sr_, lp, q);
        for (int c = 0; c < 2; ++c) { flav_[c].setCoeffs(h); flav2_[c].setCoeffs(l); }
    }

    big::FxParams readFx() const
    {
        big::FxParams p;
        p.eqOn = getBool(kEqOn); p.eqLowF = 150; p.eqLowG = get(kEqLow); p.eqMidF = 1200; p.eqMidQ = 0.8f; p.eqMidG = get(kEqMid);
        p.eqHighF = 6000; p.eqHighG = get(kEqHigh);
        p.phOn = getBool(kPhOn); p.phRate = get(kPhRate); p.phDepth = get(kPhDepth) * 0.01f; p.phStages = 6; p.phMix = get(kPhMix) * 0.01f;
        p.chOn = getBool(kChOn); p.chSpeed = get(kChSpeed); p.chDepth = get(kChDepth) * 0.01f; p.chMix = get(kChMix) * 0.01f;
        p.dlOn = getBool(kDlOn); p.dlTimeMs = get(kDlTime); p.dlFb = get(kDlFb) * 0.01f; p.dlMix = get(kDlMix) * 0.01f;
        p.rvOn = getBool(kRvOn); p.rvType = getInt(kRvType); p.rvDecay = get(kRvDecay); p.rvMix = get(kRvMix) * 0.01f;
        return p;
    }

    Voice voices_[kNumVoices];
    Lp2 sec_[kSections], gl_[2];
    float secG_[kSections] = {0};
    Ensemble ens_;
    Biquad flav_[2], flav2_[2]; float flavKey_[1] = {-1.0f};
    big::FxChain fx_;
    big::SmoothLimiter lim_; float chordG_ = 1.0f, chordA_ = 0.001f;
    MidiControllers controllers_;
    Smoother volume_;
    bool sustainDown_ = false;
    float bendSemis_ = 0.0f, vibPh_ = 0.0f, vibFade_ = 0.0f, sr_ = 44100.0f;
    uint32_t counter_ = 0, nz_ = 12345u;
};

MPC_PLUGIN_ENTRY(Woodi)
