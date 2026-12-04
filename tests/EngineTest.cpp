// Offline checks of the Bliss Phil engine, plus a demo render.
// Usage: BlissEngineTest [demo.wav]
#include "../Source/BlissEngine.h"
#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok) ++failures;
}

struct Stats { float peak = 0; double sumSq = 0; long count = 0; bool finite = true;
    void add (float x) { if (! std::isfinite (x)) finite = false; peak = std::max (peak, std::abs (x)); sumSq += (double) x * x; ++count; }
    float rmsDb() const { return count ? 10.0f * std::log10 ((float) (sumSq / count) + 1e-20f) : -200.0f; }
    float peakDb() const { return 20.0f * std::log10 (peak + 1e-20f); } };

static void writeWav (const char* path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (! f) return;
    const uint32_t frames = (uint32_t) l.size(), dataBytes = frames * 4;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
    {
        int16_t a = (int16_t) std::lround (std::clamp (l[i], -1.0f, 1.0f) * 32767.0f);
        int16_t b = (int16_t) std::lround (std::clamp (r[i], -1.0f, 1.0f) * 32767.0f);
        std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f);
    }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    const int sr = 48000, block = 512;

    // 1. Silence in, silence out
    {
        bliss::Engine e; e.prepare (sr, block); e.setSettings ({});
        std::vector<float> l (block), r (block);
        Stats s;
        for (int b = 0; b < 100; ++b) { e.render (l.data(), r.data(), block); for (int i = 0; i < block; ++i) s.add (l[i]); }
        check (s.peak < 1.0e-6f, "no notes gives silence");
    }

    // 2. A single note at every Bliss setting: sensible level, no NaNs, frees its voice
    for (float blissAmount : { 0.0f, 0.5f, 1.0f })
    {
        bliss::Engine e; e.prepare (sr, block);
        bliss::Settings set; set.bliss = blissAmount; e.setSettings (set);
        std::vector<float> l (block), r (block);
        Stats held, tail;
        e.noteOn (60, 0.8f);
        for (int b = 0; b < sr / block; ++b) { e.render (l.data(), r.data(), block); for (int i = 0; i < block; ++i) { held.add (l[i]); held.add (r[i]); } }
        e.noteOff (60);
        for (int b = 0; b < 16 * sr / block; ++b)
        {
            e.render (l.data(), r.data(), block);
            if (b > 14 * sr / block) for (int i = 0; i < block; ++i) tail.add (l[i]);
        }
        char msg[200];
        std::snprintf (msg, sizeof msg, "bliss %.1f: one note peak %.1f dB, rms %.1f dB", blissAmount, held.peakDb(), held.rmsDb());
        check (held.finite && held.peakDb() < -4.0f && held.rmsDb() > -32.0f, msg);
        std::snprintf (msg, sizeof msg, "bliss %.1f: voice frees up and tail dies away (tail peak %.1f dB)", blissAmount, tail.peakDb());
        check (e.activeVoices() == 0 && tail.peakDb() < -70.0f, msg);
    }

    // 3. A big chord with everything up does not slam into the clipper
    {
        bliss::Engine e; e.prepare (sr, block);
        bliss::Settings set; set.bliss = 1.0f; set.deep = set.body = set.shine = 1.0f; set.organ = set.pluck = set.air = set.warble = 1.0f;
        e.setSettings (set);
        for (int n : { 48, 55, 60, 64, 67, 71, 74 }) e.noteOn (n, 1.0f);
        std::vector<float> l (block), r (block);
        Stats s;
        for (int b = 0; b < 3 * sr / block; ++b) { e.render (l.data(), r.data(), block); for (int i = 0; i < block; ++i) { s.add (l[i]); s.add (r[i]); } }
        char msg[200]; std::snprintf (msg, sizeof msg, "seven-note chord, everything up: peak %.1f dB", s.peakDb());
        check (s.finite && s.peak < 1.0f, msg);
    }

    // 4. More notes than voices: stealing works and nothing breaks
    {
        bliss::Engine e; e.prepare (sr, block); e.setSettings ({});
        std::vector<float> l (block), r (block);
        Stats s;
        for (int n = 30; n < 90; ++n) { e.noteOn (n, 0.7f); e.render (l.data(), r.data(), 64); for (int i = 0; i < 64; ++i) s.add (l[i]); }
        check (s.finite && e.activeVoices() <= bliss::Tuning::maxVoices, "voice stealing with 60 notes held");
        e.allNotesOff();
        for (int b = 0; b < 20 * sr / block; ++b) e.render (l.data(), r.data(), block);
        check (e.activeVoices() == 0, "all notes off frees every voice");
    }

    // 5. Sustain pedal holds notes after the keys come up
    {
        bliss::Engine e; e.prepare (sr, block); e.setSettings ({});
        std::vector<float> l (block), r (block);
        e.setSustain (true); e.noteOn (64, 0.8f);
        e.render (l.data(), r.data(), block); e.noteOff (64);
        for (int b = 0; b < 4 * sr / block; ++b) e.render (l.data(), r.data(), block);
        const bool held = e.activeVoices() == 1;
        e.setSustain (false);
        for (int b = 0; b < 16 * sr / block; ++b) e.render (l.data(), r.data(), block);
        check (held && e.activeVoices() == 0, "sustain pedal holds then releases");
    }

    // 6. Pad on its own: fades in, sensible level, fades out and frees the voice
    {
        bliss::Engine e; e.prepare (sr, block);
        bliss::Settings set; set.organ = 0; set.pluck = 0; set.air = 0; set.pad = 1.0f; e.setSettings (set);
        std::vector<float> l (block), r (block);
        Stats first, held;
        for (int n : { 53, 57, 60, 64 }) e.noteOn (n, 0.8f);
        for (int b = 0; b < 4 * sr / block; ++b)
        {
            e.render (l.data(), r.data(), block);
            for (int i = 0; i < block; ++i) (b < 20 * sr / 1000 / block + 1 ? first : held).add (l[i]);
        }
        char msg[200];
        std::snprintf (msg, sizeof msg, "pad chord fades in (first 20ms peak %.1f dB), then holds at peak %.1f dB, rms %.1f dB",
                       first.peakDb(), held.peakDb(), held.rmsDb());
        check (held.finite && first.peakDb() < held.peakDb() - 20.0f && held.peakDb() < -3.0f && held.rmsDb() > -30.0f, msg);
        e.allNotesOff();
        for (int b = 0; b < 25 * sr / block; ++b) e.render (l.data(), r.data(), block);
        check (e.activeVoices() == 0, "pad releases and frees its voices");
    }

    // 7. Build all the way up on a big chord, then straight back down
    {
        bliss::Engine e; e.prepare (sr, block);
        bliss::Settings set; set.pad = 1.0f; set.bliss = 0.6f; e.setSettings (set);
        for (int n : { 48, 55, 60, 64, 67, 71 }) e.noteOn (n, 1.0f);
        std::vector<float> l (block), r (block);
        Stats before, built;
        for (int b = 0; b < 3 * sr / block; ++b) { e.render (l.data(), r.data(), block); for (int i = 0; i < block; ++i) before.add (l[i]); }
        set.build = 1.0f; e.setSettings (set);
        for (int b = 0; b < 3 * sr / block; ++b) { e.render (l.data(), r.data(), block); for (int i = 0; i < block; ++i) { built.add (l[i]); built.add (r[i]); } }
        char msg[200];
        std::snprintf (msg, sizeof msg, "full Build: louder and brighter (rms %.1f -> %.1f dB), peak %.1f dB", before.rmsDb(), built.rmsDb(), built.peakDb());
        check (built.finite && built.rmsDb() > before.rmsDb() && built.peak < 0.95f, msg);
        set.build = 0.0f; e.setSettings (set);
        e.allNotesOff();
        for (int b = 0; b < 30 * sr / block; ++b) e.render (l.data(), r.data(), block);
        check (e.activeVoices() == 0, "drops back and frees everything");
    }

    // 8. Demo: soft chords with plucks over the top, Bliss rising through the second pass
    if (argc > 1)
    {
        const float beat = 60.0f / 78.0f;
        const int chords[4][5] = { { 53, 57, 60, 64, -1 }, { 52, 55, 59, 62, -1 }, { 50, 53, 57, 60, 64 }, { 48, 52, 55, 59, -1 } };
        const int arp[4][4]    = { { 72, 76, 79, 81 }, { 71, 74, 79, 76 }, { 69, 72, 76, 77 }, { 67, 71, 74, 76 } };
        const float total = 32 * beat + 9.0f;
        const int frames = (int) (total * sr);

        bliss::Engine keys, plucks;
        keys.prepare (sr, block); plucks.prepare (sr, block);
        std::vector<float> outL ((size_t) frames), outR ((size_t) frames), l (block), r (block), l2 (block), r2 (block);

        struct Event { int frame; int engine; int note; float vel; };
        std::vector<Event> events;
        for (int pass = 0; pass < 2; ++pass)
            for (int c = 0; c < 4; ++c)
            {
                const float start = (float) (pass * 16 + c * 4) * beat;
                for (int k = 0; k < 5; ++k)
                    if (chords[c][k] > 0)
                    {
                        events.push_back ({ (int) ((start + 0.012f * k) * sr), 0, chords[c][k], 0.75f });
                        events.push_back ({ (int) ((start + 4 * beat - 0.05f) * sr), 0, chords[c][k], 0.0f });
                    }
                for (int step = 0; step < 8; ++step)
                {
                    const int note = arp[c][step % 4] + (step >= 4 && pass == 1 ? 12 : 0);
                    const float t = start + step * beat * 0.5f;
                    events.push_back ({ (int) (t * sr), 1, note, step % 2 ? 0.55f : 0.8f });
                    events.push_back ({ (int) ((t + beat * 0.4f) * sr), 1, note, 0.0f });
                }
            }
        std::sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.frame < b.frame || (a.frame == b.frame && a.vel < b.vel); });

        size_t next = 0;
        Stats s;
        for (int pos = 0; pos < frames; pos += block)
        {
            const float t = (float) pos / (float) sr;
            // Pass one: soft pad and organ with plucks. Pass two: Build rises over 16 beats, then drops.
            const float passTwo = 16 * beat;
            const float b = 0.45f;
            const float build = t < passTwo ? 0.0f : std::min (1.0f, (t - passTwo) / (16 * beat));
            const bool dropped = t >= 32 * beat;
            bliss::Settings k; k.bliss = b; k.organ = 0.45f; k.pad = 0.9f; k.pluck = 0.0f; k.air = 0.3f; k.warble = 0.3f;
            k.build = dropped ? 0.0f : build;
            bliss::Settings p; p.bliss = b; p.organ = 0.0f; p.pad = 0.0f; p.pluck = 0.7f; p.air = 0.0f; p.warble = 0.3f;
            p.build = k.build;
            keys.setSettings (k); plucks.setSettings (p);

            const int n = std::min (block, frames - pos);
            int done = 0;
            while (done < n)
            {
                int until = n;
                while (next < events.size() && events[next].frame <= pos + done)
                {
                    auto& ev = events[next++];
                    auto& eng = ev.engine == 0 ? keys : plucks;
                    if (ev.vel > 0) eng.noteOn (ev.note, ev.vel); else eng.noteOff (ev.note);
                }
                if (next < events.size()) until = std::min (n, events[next].frame - pos);
                const int len = std::max (1, until - done);
                keys.render (l.data(), r.data(), len);
                plucks.render (l2.data(), r2.data(), len);
                for (int i = 0; i < len; ++i)
                {
                    outL[(size_t) (pos + done + i)] = l[(size_t) i] + l2[(size_t) i] * 0.8f;
                    outR[(size_t) (pos + done + i)] = r[(size_t) i] + r2[(size_t) i] * 0.8f;
                    s.add (outL[(size_t) (pos + done + i)]);
                }
                done += len;
            }
        }
        writeWav (argv[1], outL, outR, sr);
        char msg[200]; std::snprintf (msg, sizeof msg, "demo rendered: peak %.1f dB, rms %.1f dB", s.peakDb(), s.rmsDb());
        check (s.finite && s.peak < 1.0f, msg);
    }

    std::printf ("\n%s\n", failures == 0 ? "All engine tests passed." : "SOME TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
