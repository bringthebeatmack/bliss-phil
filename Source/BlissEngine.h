// Bliss Phil sound engine: soft organ, pluck and air, through a Leslie,
// tape warble, tone and a big lush reverb. The Bliss knob drives the lot.
//
// Plain C++ with no JUCE dependency, so it can be tested offline.
// All the sound-shaping numbers live in the Tuning block below.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bliss
{

//==============================================================================
// Tuning
namespace Tuning
{
    // Tone: the Bliss knob opens the lowpass from soft to bright.
    constexpr float toneClosedHz = 2600.0f;
    constexpr float toneOpenHz   = 15000.0f;

    // Leslie speeds (Hz) for the treble horn and the bass drum.
    constexpr float hornSlow = 0.80f, hornFast = 6.70f;
    constexpr float drumSlow = 0.67f, drumFast = 5.90f;
    // How far the Bliss knob alone speeds up the slow Leslie (0..1 of the way to fast).
    constexpr float blissLeslie = 0.35f;
    // Speed-up and slow-down times (seconds), like a real cabinet: horn is quick, drum is heavy.
    constexpr float hornAccel = 0.7f, hornDecel = 1.6f;
    constexpr float drumAccel = 3.5f, drumDecel = 4.5f;

    // Organ release (seconds) at Bliss 0 and Bliss 1.
    constexpr float releaseMin = 0.25f, releaseMax = 1.8f;
    constexpr float organAttack = 0.008f;

    // Pluck ring time (seconds to fade away) at Bliss 0 and Bliss 1.
    constexpr float pluckRingMin = 2.5f, pluckRingMax = 5.5f;

    // Reverb: decay time (seconds) and wet level at Bliss 0 and 1.
    constexpr float reverbDecayMin = 2.2f, reverbDecayMax = 9.0f;
    constexpr float reverbWetMin = 0.10f, reverbWetMax = 0.62f;
    // Dry level drops a little as the wash comes in.
    constexpr float dryDuck = 0.30f;

    // Tape warble: wow depth in milliseconds at full.
    constexpr float wowMs = 2.4f, flutterMs = 0.12f, driftMs = 0.9f;
    constexpr float blissWarble = 0.5f;

    // Pad: fade-in and fade-out times (seconds) at Bliss 0 and Bliss 1.
    constexpr float padAttackMin = 0.9f,  padAttackMax = 2.4f;
    constexpr float padReleaseMin = 1.6f, padReleaseMax = 4.5f;
    // Detune of the pad's five oscillators, in cents, and where each sits left to right.
    constexpr float padDetune[5] = { -13.0f, -5.5f, 0.0f, 6.0f, 12.5f };
    constexpr float padSpread[5] = { 0.12f, 0.32f, 0.5f, 0.68f, 0.88f };
    // Pad filter (Hz): closed and fully open (Bliss and Build both open it).
    constexpr float padClosedHz = 650.0f, padOpenHz = 9000.0f;

    // Build: what full Build adds.
    constexpr float buildPitchSemitones = 1.5f;  // pitch lift
    constexpr float buildRiserLevel = 0.22f;     // white noise riser
    constexpr float buildReverbWet = 0.30f;      // extra reverb
    constexpr float buildReverbDecay = 4.0f;     // extra seconds of tail

    constexpr int maxVoices = 16;
}

constexpr float pi    = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

//==============================================================================
// Small building blocks

struct SineTable
{
    static constexpr int size = 4096;
    std::array<float, size + 1> data;
    SineTable() { for (int i = 0; i <= size; ++i) data[(size_t) i] = std::sin (twoPi * (float) i / (float) size); }
    // phase in 0..1
    float operator() (float phase) const noexcept
    {
        const float p = phase * (float) size;
        const int i = (int) p;
        const float f = p - (float) i;
        return data[(size_t) i] + f * (data[(size_t) i + 1] - data[(size_t) i]);
    }
};

inline const SineTable& sine() { static const SineTable table; return table; }

struct Noise
{
    uint32_t state = 0x9e3779b9u;
    float next() noexcept
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) (int32_t) state * (1.0f / 2147483648.0f);
    }
    float next01() noexcept { return next() * 0.5f + 0.5f; }
};

// Zero-delay state variable filter (lowpass, bandpass and highpass outputs).
struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1;
    void set (float sampleRate, float freq, float q) noexcept
    {
        freq = std::clamp (freq, 10.0f, sampleRate * 0.45f);
        const float g = std::tan (pi * freq / sampleRate);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }
    void process (float x, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float lowpass (float x) noexcept  { float l, b, h; process (x, l, b, h); return l; }
    float bandpass (float x) noexcept { float l, b, h; process (x, l, b, h); return b; }
    float highpass (float x) noexcept { float l, b, h; process (x, l, b, h); return h; }
};

// Delay line with fractional (linear) reads.
struct DelayLine
{
    std::vector<float> buffer;
    int mask = 0, write = 0;

    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x) noexcept { buffer[(size_t) write] = x; write = (write + 1) & mask; }
    // delay in samples, measured back from the most recently pushed sample (1 = last pushed)
    float read (float delay) const noexcept
    {
        const float pos = (float) write - delay;
        const int i0 = (int) std::floor (pos);
        const float f = pos - (float) i0;
        const float a = buffer[(size_t) (i0 & mask)];
        const float b = buffer[(size_t) ((i0 + 1) & mask)];
        return a + f * (b - a);
    }
};

inline float smoothTowards (float current, float target, float coef) noexcept
{
    return target + (current - target) * coef;
}

//==============================================================================
// Controls, all 0..1 apart from volume (linear gain).
struct Settings
{
    float bliss  = 0.25f;
    float deep   = 0.75f, body = 1.0f, shine = 0.25f;  // drawbars
    float organ  = 0.8f, pluck = 0.5f, pad = 0.5f, air = 0.3f, warble = 0.3f;
    float build  = 0.0f;
    bool  leslieFast = false;
    float volume = 1.0f;
};

//==============================================================================
// Organ partials: footages 16', 5 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1'
static constexpr int numPartials = 9;
static constexpr std::array<float, numPartials> partialRatios { 0.5f, 1.5f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f };

struct Voice
{
    int note = -1;
    float velocity = 0;
    bool keyDown = false, sustained = false;
    uint64_t startedAt = 0;

    // Organ
    std::array<float, numPartials> phase {}, increment {};
    std::array<float, numPartials> foldGain {};
    float organEnv = 0;
    bool organReleasing = false;
    bool organActive = false;

    // Pluck: a soft plucked string (Karplus-Strong) plus a warm tine
    DelayLine string;
    float stringDelay = 100, stringLoss = 0.99f, stringLast = 0;
    float tinePhase = 0, tineInc = 0, tineEnv = 0, tineDecay = 0.9999f;
    float pluckGate = 0;
    bool pluckActive = false;
    float pan = 0.5f;

    // Pad: five softly detuned saws, a warm sine and an octave shimmer
    std::array<float, 5> padPhase {};
    std::array<float, 5> padInc {};
    float padSinePhase = 0, padSineInc = 0, shimmerPhase = 0;
    float padEnv = 0;
    bool padReleasing = false, padActive = false;

    // Air: a breath of filtered noise that follows the note
    Svf breath;
    Noise noise;

    bool isActive() const noexcept { return organActive || pluckActive || padActive; }
};

//==============================================================================
class Leslie
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        crossover.set (sr, 800.0f, 0.707f);
        hornDelay.prepare ((int) (sr * 0.01f));
        drumDelay.prepare ((int) (sr * 0.01f));
        hornRate = Tuning::hornSlow;
        drumRate = Tuning::drumSlow;
    }

    void reset()
    {
        crossover.reset();
        hornDelay.clear();
        drumDelay.clear();
    }

    // speed: 0 = slow, 1 = fast (anything between is in between)
    void process (const float* in, float* left, float* right, int numSamples, float speed) noexcept
    {
        const float hornTarget = Tuning::hornSlow + (Tuning::hornFast - Tuning::hornSlow) * speed;
        const float drumTarget = Tuning::drumSlow + (Tuning::drumFast - Tuning::drumSlow) * speed;
        const float n = (float) numSamples;
        hornRate = smoothTowards (hornRate, hornTarget,
                                  std::exp (-n / ((hornTarget > hornRate ? Tuning::hornAccel : Tuning::hornDecel) * 0.33f * sampleRate)));
        drumRate = smoothTowards (drumRate, drumTarget,
                                  std::exp (-n / ((drumTarget > drumRate ? Tuning::drumAccel : Tuning::drumDecel) * 0.33f * sampleRate)));

        const float hornInc = hornRate / sampleRate;
        const float drumInc = drumRate / sampleRate;
        const float ms = sampleRate * 0.001f;

        for (int i = 0; i < numSamples; ++i)
        {
            float low, band, high;
            crossover.process (in[i], low, band, high);
            hornDelay.push (high);
            drumDelay.push (low);

            // Two mics either side of the cabinet hear the rotor at different angles.
            const float hL = sine() (hornPhase);
            const float hR = sine() (wrap (hornPhase + 0.3f));
            const float cL = sine() (wrap (hornPhase + 0.25f));
            const float cR = sine() (wrap (hornPhase + 0.55f));
            const float hornL = hornDelay.read (ms * (1.4f + 0.55f * hL)) * (1.0f + 0.38f * cL);
            const float hornR = hornDelay.read (ms * (1.4f + 0.55f * hR)) * (1.0f + 0.38f * cR);

            const float dL = sine() (wrap (drumPhase + 0.25f));
            const float dR = sine() (wrap (drumPhase + 0.55f));
            const float drumL = drumDelay.read (ms * (1.0f + 0.25f * sine() (drumPhase))) * (1.0f + 0.18f * dL);
            const float drumR = drumDelay.read (ms * (1.0f + 0.25f * sine() (wrap (drumPhase + 0.3f)))) * (1.0f + 0.18f * dR);

            left[i]  = hornL + drumL;
            right[i] = hornR + drumR;

            hornPhase = wrap (hornPhase + hornInc);
            drumPhase = wrap (drumPhase + drumInc);
        }
    }

    float getHornPhase() const noexcept { return hornPhase; }
    float getHornRate() const noexcept { return hornRate; }

private:
    static float wrap (float p) noexcept { return p >= 1.0f ? p - 1.0f : p; }

    float sampleRate = 44100.0f;
    Svf crossover;
    DelayLine hornDelay, drumDelay;
    float hornPhase = 0, drumPhase = 0.4f;
    float hornRate = 0, drumRate = 0;
};

//==============================================================================
// Lush reverb: diffusers into an 8-line feedback delay network with slowly
// moving delay times, so the tail shimmers rather than rings.
class LushReverb
{
public:
    void prepare (float sr)
    {
        sampleRate = sr;
        const float scale = sr / 44100.0f;
        predelay.prepare ((int) (sr * 0.05f));
        static constexpr int diffLengths[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i)
        {
            diffusers[(size_t) i].prepare ((int) (diffLengths[i] * scale) + 2);
            diffLength[(size_t) i] = (float) (int) (diffLengths[i] * scale);
        }
        static constexpr float lineMs[numLines] = { 37.1f, 41.9f, 47.3f, 53.7f, 59.3f, 67.1f, 73.9f, 79.7f };
        for (int i = 0; i < numLines; ++i)
        {
            lineLength[(size_t) i] = lineMs[i] * 0.001f * sr;
            lines[(size_t) i].prepare ((int) (lineLength[(size_t) i] + sr * 0.004f));
            damping[(size_t) i] = 0;
            lfoPhase[(size_t) i] = (float) i / (float) numLines;
            lfoInc[(size_t) i] = (0.07f + 0.031f * (float) i) / sr;
        }
        inputHighpass.set (sr, 180.0f, 0.707f);
        setDecay (3.0f);
    }

    void reset()
    {
        predelay.clear();
        for (auto& d : diffusers) d.clear();
        for (auto& l : lines) l.clear();
        damping.fill (0);
        inputHighpass.reset();
    }

    void setDecay (float seconds) noexcept
    {
        for (int i = 0; i < numLines; ++i)
            feedback[(size_t) i] = std::pow (10.0f, -3.0f * lineLength[(size_t) i] / (seconds * sampleRate));
    }

    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
    {
        const float dampCoef = std::exp (-twoPi * 5200.0f / sampleRate);
        const float modDepth = sampleRate * 0.0011f;
        const float pre = sampleRate * 0.022f;

        for (int s = 0; s < numSamples; ++s)
        {
            float x = inputHighpass.highpass (0.5f * (inL[s] + inR[s]));
            predelay.push (x);
            x = predelay.read (pre);

            for (int d = 0; d < 4; ++d)
            {
                auto& line = diffusers[(size_t) d];
                const float delayed = line.read (diffLength[(size_t) d]);
                const float v = x + 0.6f * delayed;
                line.push (v);
                x = delayed - 0.6f * v;
            }

            std::array<float, numLines> out;
            float sum = 0;
            for (int i = 0; i < numLines; ++i)
            {
                auto& phase = lfoPhase[(size_t) i];
                phase += lfoInc[(size_t) i];
                if (phase >= 1.0f) phase -= 1.0f;
                const float delay = lineLength[(size_t) i] + modDepth * (1.0f + sine() (phase));
                float y = lines[(size_t) i].read (delay);
                damping[(size_t) i] = y + (damping[(size_t) i] - y) * dampCoef;
                y = damping[(size_t) i] * feedback[(size_t) i];
                out[(size_t) i] = y;
                sum += y;
            }

            // Householder mix: every line feeds every other line
            const float mix = sum * (2.0f / (float) numLines);
            float l = 0, r = 0;
            for (int i = 0; i < numLines; ++i)
            {
                const float sign = (i & 1) ? -1.0f : 1.0f;
                lines[(size_t) i].push (out[(size_t) i] - mix + x * sign * 0.5f);
                l += out[(size_t) i] * ((i & 2) ? -1.0f : 1.0f);
                r += out[(size_t) i] * sign;
            }
            outL[s] = l * 0.35f;
            outR[s] = r * 0.35f;
        }
    }

private:
    static constexpr int numLines = 8;
    float sampleRate = 44100.0f;
    DelayLine predelay;
    std::array<DelayLine, 4> diffusers;
    std::array<float, 4> diffLength {};
    std::array<DelayLine, numLines> lines;
    std::array<float, numLines> lineLength {}, feedback {}, damping {}, lfoPhase {}, lfoInc {};
    Svf inputHighpass;
};

//==============================================================================
class Engine
{
public:
    void prepare (double sr, int maxBlock)
    {
        sampleRate = (float) sr;
        organBus.assign ((size_t) maxBlock, 0.0f);
        pluckL.assign ((size_t) maxBlock, 0.0f);
        pluckR.assign ((size_t) maxBlock, 0.0f);
        padL.assign ((size_t) maxBlock, 0.0f);
        padR.assign ((size_t) maxBlock, 0.0f);
        mixL.assign ((size_t) maxBlock, 0.0f);
        mixR.assign ((size_t) maxBlock, 0.0f);
        wetL.assign ((size_t) maxBlock, 0.0f);
        wetR.assign ((size_t) maxBlock, 0.0f);

        uint32_t seed = 12345;
        for (auto& v : voices)
        {
            v.string.prepare ((int) (sampleRate / 15.0f));
            v.noise.state = (seed = seed * 1664525u + 1013904223u) | 1u;
        }

        leslie.prepare (sampleRate);
        reverb.prepare (sampleRate);
        for (auto& w : warbleDelay) w.prepare ((int) (sampleRate * 0.03f));
        hissFilter.set (sampleRate, 4000.0f, 0.707f);
        crackleFilter.set (sampleRate, 2500.0f, 0.707f);
        reset();
    }

    void reset()
    {
        for (auto& v : voices)
        {
            v.note = -1; v.keyDown = v.sustained = false;
            v.organActive = v.pluckActive = v.padActive = false;
            v.organEnv = 0; v.pluckGate = 0; v.tineEnv = 0; v.padEnv = 0;
            v.string.clear();
            v.breath.reset();
        }
        leslie.reset();
        reverb.reset();
        for (auto& w : warbleDelay) w.clear();
        for (auto& t : tone) t.reset();
        for (auto& f : padFilter) f.reset();
        for (auto& f : riserFilter) f.reset();
        appliedLift = 1.0f;
        activity = 0;
        sustainPedal = false;
        current = target;
        first = true;
    }

    void setSettings (const Settings& s) noexcept { target = s; }

    //--------------------------------------------------------------------------
    void noteOn (int note, float velocity)
    {
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (candidate.note == note && candidate.isActive()) { v = &candidate; break; }
        if (v == nullptr)
            for (auto& candidate : voices)
                if (! candidate.isActive()) { v = &candidate; break; }
        if (v == nullptr)
        {
            // Steal: the oldest released voice, otherwise the oldest of all
            for (auto& candidate : voices)
                if (! candidate.keyDown && (v == nullptr || candidate.startedAt < v->startedAt)) v = &candidate;
            if (v == nullptr)
                for (auto& candidate : voices)
                    if (v == nullptr || candidate.startedAt < v->startedAt) v = &candidate;
        }

        const bool wasActive = v->isActive();
        v->note = note;
        v->velocity = velocity;
        v->keyDown = true;
        v->sustained = false;
        v->startedAt = ++clock;
        v->organReleasing = false;
        v->organActive = true;
        v->padReleasing = false;
        v->padActive = true;
        v->pan = std::clamp (0.5f + (float) (note - 60) / 48.0f * 0.45f, 0.1f, 0.9f);

        const float freq = noteFrequency (note);
        if (! wasActive)
        {
            v->organEnv = 0;
            for (int p = 0; p < numPartials; ++p)
                v->phase[(size_t) p] = v->noise.next01(); // tonewheels never stop turning
            for (auto& ph : v->padPhase) ph = v->noise.next01();
            v->padEnv = 0;
            v->breath.reset();
        }

        // Pluck: fill the string with a soft, dark burst of noise
        const float period = sampleRate / freq;
        v->stringDelay = std::clamp (period - 0.5f, 2.0f, (float) v->string.buffer.size() - 4.0f);
        v->string.clear();
        const float darkness = 0.82f - 0.25f * velocity;   // harder hits are a little brighter
        float lp = 0, previous = 0;
        const int fill = (int) std::ceil (v->stringDelay) + 2;
        for (int i = 0; i < fill; ++i)
        {
            const float x = v->noise.next();
            lp = x + (lp - x) * darkness;
            const float y = lp - previous * 0.5f; // take out some of the low thump
            previous = lp;
            v->string.push (y * 1.6f);
        }
        v->stringLast = 0;
        const float ring = Tuning::pluckRingMin + (Tuning::pluckRingMax - Tuning::pluckRingMin) * current.bliss;
        v->stringLoss = std::pow (0.001f, 1.0f / (freq * ring));
        v->tinePhase = 0.25f;
        v->tineEnv = 1.0f;
        v->tineDecay = std::pow (0.001f, 1.0f / (sampleRate * ring * 0.45f));
        v->pluckGate = 1.0f;
        v->pluckActive = true;

        updateIncrements (*v);
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.note == note && v.keyDown)
            {
                v.keyDown = false;
                if (sustainPedal) v.sustained = true;
                else              v.organReleasing = v.padReleasing = true;
            }
    }

    void setSustain (bool down)
    {
        sustainPedal = down;
        if (! down)
            for (auto& v : voices)
                if (v.sustained) { v.sustained = false; v.organReleasing = v.padReleasing = true; }
    }

    void setPitchBend (float semitones)
    {
        bendRatio = std::pow (2.0f, semitones / 12.0f);
        retuneAll();
    }

    void setModWheel (float value) noexcept { modWheel = value; }

    void allNotesOff()
    {
        for (auto& v : voices) { v.keyDown = false; v.sustained = false; v.organReleasing = v.padReleasing = true; }
        sustainPedal = false;
    }

    //--------------------------------------------------------------------------
    // Adds nothing: overwrites left/right with the synth's output.
    void render (float* left, float* right, int numSamples)
    {
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (subBlock, numSamples - done);
            renderChunk (left + done, right + done, n);
            done += n;
        }
    }

    int activeVoices() const noexcept
    {
        int count = 0;
        for (auto& v : voices) if (v.isActive()) ++count;
        return count;
    }

    float getHornPhase() const noexcept { return leslie.getHornPhase(); }
    float getHornRate() const noexcept  { return leslie.getHornRate(); }

private:
    static constexpr int subBlock = 32;

    static float noteFrequency (int note) noexcept { return 440.0f * std::pow (2.0f, (float) (note - 69) / 12.0f); }

    void retuneAll() noexcept
    {
        for (auto& v : voices)
            if (v.isActive()) updateIncrements (v);
    }

    void updateIncrements (Voice& v) noexcept
    {
        const float freq = noteFrequency (v.note) * bendRatio * appliedLift;
        for (int p = 0; p < numPartials; ++p)
        {
            float f = freq * partialRatios[(size_t) p];
            // Tonewheel foldback: the top wheels run out, so high partials drop an octave
            while (f > 6000.0f) f *= 0.5f;
            v.increment[(size_t) p] = f / sampleRate;
            v.foldGain[(size_t) p] = (f < sampleRate * 0.45f) ? 1.0f : 0.0f;
        }
        v.stringDelay = std::clamp (sampleRate / freq - 0.5f, 2.0f, (float) v.string.buffer.size() - 4.0f);
        v.tineInc = freq / sampleRate;
        v.breath.set (sampleRate, std::clamp (freq * 2.0f, 400.0f, 7000.0f), 1.3f);
        for (int o = 0; o < 5; ++o)
            v.padInc[(size_t) o] = freq * std::pow (2.0f, Tuning::padDetune[o] / 1200.0f) / sampleRate;
        v.padSineInc = freq / sampleRate;
    }

    // Saw with the corners smoothed off so it doesn't fizz (polyBLEP)
    static float saw (float& phase, float inc) noexcept
    {
        const float t = phase;
        float y = 2.0f * t - 1.0f;
        if (t < inc)             { const float x = t / inc;          y -= x + x - x * x - 1.0f; }
        else if (t > 1.0f - inc) { const float x = (t - 1.0f) / inc; y -= x * x + x + x + 1.0f; }
        phase += inc;
        if (phase >= 1.0f) phase -= 1.0f;
        return y;
    }

    void renderChunk (float* left, float* right, int n)
    {
        // Ease the controls towards where they've been set
        const float coef = first ? 0.0f : std::exp (-(float) n / (0.02f * sampleRate));
        first = false;
        auto ease = [coef] (float& c, float t) { c = smoothTowards (c, t, coef); };
        ease (current.bliss, target.bliss);
        ease (current.deep, target.deep);   ease (current.body, target.body);  ease (current.shine, target.shine);
        ease (current.organ, target.organ); ease (current.pluck, target.pluck);
        ease (current.pad, target.pad);     ease (current.build, target.build);
        ease (current.air, target.air);     ease (current.warble, target.warble);
        ease (current.volume, target.volume);
        const float b = current.bliss;
        const float build = current.build;

        // Build lifts the pitch, mostly towards the top of the knob
        const float lift = std::pow (2.0f, Tuning::buildPitchSemitones * build * build * build / 12.0f);
        if (std::abs (lift - appliedLift) > 1.0e-5f) { appliedLift = lift; retuneAll(); }

        // Drawbar weights
        std::array<float, numPartials> weight {
            current.deep, current.deep * 0.35f, current.body, current.body * 0.6f,
            current.shine * 0.55f, current.shine * 0.6f, current.shine * 0.3f, current.shine * 0.25f, current.shine * 0.35f };
        float weightSum = 0;
        for (auto w : weight) weightSum += w;
        const float organGain = current.organ * 0.2f / std::sqrt (1.0f + weightSum);
        const float pluckGain = current.pluck * 0.3f;
        const float breathGain = current.air * 0.45f;
        const float padGain = current.pad * 0.05f * (1.0f - 0.3f * build); // the open filter adds plenty of level by itself
        const float shimmerGain = 0.10f + 0.22f * b;
        const float padAttackStep = 1.0f / ((Tuning::padAttackMin + (Tuning::padAttackMax - Tuning::padAttackMin) * b) * sampleRate);
        const float padReleaseCoef = std::pow (0.001f, 1.0f / ((Tuning::padReleaseMin + (Tuning::padReleaseMax - Tuning::padReleaseMin) * b) * sampleRate));
        std::array<float, 5> spreadL, spreadR;
        for (int o = 0; o < 5; ++o)
        {
            spreadL[(size_t) o] = std::sqrt (1.0f - Tuning::padSpread[o]);
            spreadR[(size_t) o] = std::sqrt (Tuning::padSpread[o]);
        }
        shimmerLfo += (float) n * 0.13f / sampleRate;
        if (shimmerLfo >= 1.0f) shimmerLfo -= 1.0f;
        const float shimmerWobble = 0.6f + 0.4f * sine() (shimmerLfo);

        const float attackStep = 1.0f / (Tuning::organAttack * sampleRate);
        const float release = Tuning::releaseMin + (Tuning::releaseMax - Tuning::releaseMin) * b;
        const float releaseCoef = std::pow (0.001f, 1.0f / (release * sampleRate));
        const float pluckReleaseCoef = std::pow (0.001f, 1.0f / (std::max (release, 0.9f) * sampleRate));

        std::fill (organBus.begin(), organBus.begin() + n, 0.0f);
        std::fill (pluckL.begin(), pluckL.begin() + n, 0.0f);
        std::fill (pluckR.begin(), pluckR.begin() + n, 0.0f);
        std::fill (padL.begin(), padL.begin() + n, 0.0f);
        std::fill (padR.begin(), padR.begin() + n, 0.0f);

        bool anyActive = false;
        for (auto& v : voices)
        {
            if (! v.isActive()) continue;
            anyActive = true;
            const float vel = 0.6f + 0.4f * v.velocity;
            const float panL = std::sqrt (1.0f - v.pan), panR = std::sqrt (v.pan);
            const bool releasingPluck = ! v.keyDown && ! v.sustained;

            for (int i = 0; i < n; ++i)
            {
                // Organ envelope
                if (v.organActive)
                {
                    if (v.organReleasing)
                    {
                        v.organEnv *= releaseCoef;
                        if (v.organEnv < 1.0e-4f) { v.organEnv = 0; v.organActive = false; }
                    }
                    else if (v.organEnv < 1.0f)
                        v.organEnv = std::min (1.0f, v.organEnv + attackStep);
                }

                if (v.organActive)
                {
                    float organ = 0;
                    for (int p = 0; p < numPartials; ++p)
                    {
                        auto& ph = v.phase[(size_t) p];
                        organ += weight[(size_t) p] * v.foldGain[(size_t) p] * sine() (ph);
                        ph += v.increment[(size_t) p];
                        if (ph >= 1.0f) ph -= 1.0f;
                    }
                    const float env = v.organEnv * vel;
                    const float air = v.breath.bandpass (v.noise.next()) * breathGain;
                    organBus[(size_t) i] += (organ * organGain + air) * env;
                }

                // Pad
                if (v.padActive)
                {
                    if (v.padReleasing)
                    {
                        v.padEnv *= padReleaseCoef;
                        if (v.padEnv < 1.0e-4f) { v.padEnv = 0; v.padActive = false; }
                    }
                    else if (v.padEnv < 1.0f)
                        v.padEnv = std::min (1.0f, v.padEnv + padAttackStep);

                    // Ease in on a curve, so the fade-in feels smooth rather than linear
                    const float env = v.padEnv * v.padEnv * (3.0f - 2.0f * v.padEnv) * vel * padGain;
                    if (env > 0.0f)
                    {
                        float l = 0, r = 0;
                        for (int o = 0; o < 5; ++o)
                        {
                            const float x = saw (v.padPhase[(size_t) o], v.padInc[(size_t) o]);
                            l += x * spreadL[(size_t) o];
                            r += x * spreadR[(size_t) o];
                        }
                        const float warm = sine() (v.padSinePhase) * 0.9f;
                        const float shimmer = sine() (v.shimmerPhase) * shimmerGain * shimmerWobble;
                        v.padSinePhase += v.padSineInc;      if (v.padSinePhase >= 1.0f) v.padSinePhase -= 1.0f;
                        v.shimmerPhase += v.padSineInc * 2.0f; if (v.shimmerPhase >= 1.0f) v.shimmerPhase -= 1.0f;
                        padL[(size_t) i] += (l + warm + shimmer) * env;
                        padR[(size_t) i] += (r + warm + shimmer) * env;
                    }
                }

                // Pluck
                if (v.pluckActive)
                {
                    const float delayed = v.string.read (v.stringDelay);
                    const float y = (delayed + v.stringLast) * 0.5f * v.stringLoss;
                    v.stringLast = delayed;
                    v.string.push (y);

                    const float tine = sine() (v.tinePhase) * v.tineEnv;
                    v.tinePhase += v.tineInc;
                    if (v.tinePhase >= 1.0f) v.tinePhase -= 1.0f;
                    v.tineEnv *= v.tineDecay;

                    if (releasingPluck) v.pluckGate *= pluckReleaseCoef;
                    const float out = (delayed * 0.55f + tine * 0.5f) * v.pluckGate * v.velocity * pluckGain;
                    pluckL[(size_t) i] += out * panL;
                    pluckR[(size_t) i] += out * panR;

                    if (v.pluckGate < 1.0e-4f || (v.tineEnv < 1.0e-4f && std::abs (delayed) < 1.0e-5f && std::abs (y) < 1.0e-5f))
                        v.pluckActive = false;
                }
            }
            if (! v.isActive()) v.note = -1;
        }

        // Organ through the Leslie
        const float leslieSpeed = (target.leslieFast || modWheel > 0.5f) ? 1.0f : std::max (Tuning::blissLeslie * b * b, build);
        for (int i = 0; i < n; ++i)
        {
            const float x = organBus[(size_t) i] * 1.4f;
            organBus[(size_t) i] = std::tanh (x) / 1.4f; // a touch of valve warmth
        }
        leslie.process (organBus.data(), mixL.data(), mixR.data(), n, leslieSpeed);

        // Old-record air: hiss and crackle while you're playing
        activity = smoothTowards (activity, anyActive ? 1.0f : 0.0f,
                                  std::exp (-(float) n / ((anyActive ? 0.05f : 1.5f) * sampleRate)));
        const float crackleChance = 7.0f / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            float hiss = hissFilter.highpass (texture.next()) * 0.010f;
            float pop = 0;
            if (texture.next01() < crackleChance)
            {
                crackleLevel = (0.08f + 0.25f * texture.next01()) * (texture.next() > 0 ? 1.0f : -1.0f);
                cracklePan = texture.next01();
            }
            pop = crackleFilter.lowpass (crackleLevel);
            crackleLevel *= 0.6f;
            const float a = current.air * activity;
            mixL[(size_t) i] += pluckL[(size_t) i] + (hiss + pop * (1.0f - cracklePan)) * a;
            mixR[(size_t) i] += pluckR[(size_t) i] + (hiss * 0.9f + pop * cracklePan) * a;
        }

        // Pad through its own filter: Bliss opens it a little, Build opens it all the way
        const float padOpen = std::clamp (0.3f * b + build, 0.0f, 1.0f);
        const float padCutoff = Tuning::padClosedHz * std::pow (Tuning::padOpenHz / Tuning::padClosedHz, padOpen);
        const float padQ = 0.62f + 0.5f * build;
        for (auto& f : padFilter) f.set (sampleRate, padCutoff, padQ);
        // Riser: noise swept upwards as Build goes up
        const float riserLevel = Tuning::buildRiserLevel * build * build * activity;
        for (auto& f : riserFilter) f.set (sampleRate, 300.0f * std::pow (30.0f, build), 1.1f);
        for (int i = 0; i < n; ++i)
        {
            const float pl = padFilter[1].lowpass (padFilter[0].lowpass (padL[(size_t) i]));
            const float pr = padFilter[3].lowpass (padFilter[2].lowpass (padR[(size_t) i]));
            mixL[(size_t) i] += pl;
            mixR[(size_t) i] += pr;
            if (riserLevel > 0.0f)
            {
                mixL[(size_t) i] += riserFilter[0].bandpass (riserNoise[0].next()) * riserLevel;
                mixR[(size_t) i] += riserFilter[1].bandpass (riserNoise[1].next()) * riserLevel;
            }
        }

        // Tone: Bliss opens it up
        const float cutoff = Tuning::toneClosedHz * std::pow (Tuning::toneOpenHz / Tuning::toneClosedHz, std::max (b, build));
        tone[0].set (sampleRate, cutoff, 0.6f);
        tone[1].set (sampleRate, cutoff, 0.6f);
        for (int i = 0; i < n; ++i)
        {
            mixL[(size_t) i] = tone[0].lowpass (mixL[(size_t) i]);
            mixR[(size_t) i] = tone[1].lowpass (mixR[(size_t) i]);
        }

        // Tape warble: slow wow, a little flutter and a wandering drift
        const float depth = std::clamp (current.warble + Tuning::blissWarble * b, 0.0f, 1.0f);
        const float driftCoef = std::exp (-1.0f / (0.5f * sampleRate));
        const float ms = sampleRate * 0.001f;
        for (int i = 0; i < n; ++i)
        {
            wowPhase += 0.55f / sampleRate;     if (wowPhase >= 1.0f) wowPhase -= 1.0f;
            flutterPhase += 6.3f / sampleRate;  if (flutterPhase >= 1.0f) flutterPhase -= 1.0f;
            if (--driftTimer <= 0)
            {
                driftTarget = texture.next();
                driftTimer = (int) (sampleRate * (0.4f + 0.8f * texture.next01()));
            }
            drift = smoothTowards (drift, driftTarget, driftCoef);
            const float mod = depth * (Tuning::wowMs * sine() (wowPhase) + Tuning::flutterMs * sine() (flutterPhase)
                                       + Tuning::driftMs * drift);
            // Only as much delay as the wobble needs, so the keys stay tight
            const float delay = ms * (0.3f + depth * 3.6f + mod);
            warbleDelay[0].push (mixL[(size_t) i]);
            warbleDelay[1].push (mixR[(size_t) i]);
            mixL[(size_t) i] = warbleDelay[0].read (delay);
            mixR[(size_t) i] = warbleDelay[1].read (delay + ms * 0.05f * depth);
        }

        // The wash
        reverb.setDecay (Tuning::reverbDecayMin + (Tuning::reverbDecayMax - Tuning::reverbDecayMin) * b + Tuning::buildReverbDecay * build);
        reverb.process (mixL.data(), mixR.data(), wetL.data(), wetR.data(), n);
        const float wet = Tuning::reverbWetMin + (Tuning::reverbWetMax - Tuning::reverbWetMin) * std::pow (b, 1.2f)
                          + Tuning::buildReverbWet * build;
        const float dry = 1.0f - Tuning::dryDuck * b - 0.3f * build;

        for (int i = 0; i < n; ++i)
        {
            left[i]  = softClip ((mixL[(size_t) i] * dry + wetL[(size_t) i] * wet) * current.volume);
            right[i] = softClip ((mixR[(size_t) i] * dry + wetR[(size_t) i] * wet) * current.volume);
        }
    }

    static float softClip (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 0.8f) return x;
        const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
        return x < 0 ? -y : y;
    }

    float sampleRate = 44100.0f;
    std::array<Voice, Tuning::maxVoices> voices;
    uint64_t clock = 0;
    bool sustainPedal = false, first = true;
    float bendRatio = 1.0f, modWheel = 0.0f;
    Settings target, current;

    std::vector<float> organBus, pluckL, pluckR, padL, padR, mixL, mixR, wetL, wetR;
    std::array<Svf, 4> padFilter;   // two in a row per side, for a smoother slope
    std::array<Svf, 2> riserFilter;
    Noise riserNoise[2] { Noise { 0x2545f491u }, Noise { 0x7a3c19d1u } };
    float appliedLift = 1.0f, shimmerLfo = 0;
    Leslie leslie;
    LushReverb reverb;
    std::array<Svf, 2> tone;
    std::array<DelayLine, 2> warbleDelay;
    float wowPhase = 0, flutterPhase = 0.3f, drift = 0, driftTarget = 0;

    Noise texture;
    Svf hissFilter, crackleFilter;
    int driftTimer = 0;
    float crackleLevel = 0, cracklePan = 0.5f, activity = 0;
};

} // namespace bliss
