// THE ORACLE: turns the engine's measurements of the raw input into advice about the amp sim's settings,
// and LEARN turns them into Kraken settings. No JUCE, so the offline tests can check it.
//
// It only hears the sound, so it can't know which amp knob caused it: each finding says what it heard and the
// usual fix to try in the amp sim. Thresholds were set on simulated amps (test/guitar_sim.h) and are meant
// to be tuned on real amp-sim renders.
#pragma once
#include "KrakenEngine.h"
#include <string>
#include <vector>

namespace kraken
{
enum class Lamp { Unknown, Ok, Caution, Warn };

struct Check
{
    const char* name = "";  // lamp label
    Lamp lamp = Lamp::Unknown;
    std::string heard;     // what it heard (shown when not Ok)
    std::string fix;       // what to try in the amp sim
};

struct Reading
{
    float sat = 0, low = 0, mud = 0, harsh = 0, fizz = 0;   // the metrics (dB, sat 0..10)
    bool enough = false;                                    // heard enough playing for the tone checks
    float seconds = 0;
    std::vector<Check> checks;                              // GAIN SPACE LOWS MUD HARSH FIZZ LEVEL NOISE
};

inline double dbPow (float db) { return std::pow (10.0, db / 10.0); }
inline float powDb (double p) { return (float) (10.0 * std::log10 (std::max (p, 1e-30))); }

inline Reading readOracle (const OracleFeatures& o)
{
    Reading r;
    float b[OracleFeatures::kBands];
    for (int i = 0; i < OracleFeatures::kBands; ++i) b[i] = o.bandDb[(size_t) i].load (std::memory_order_relaxed);
    auto avg = [&] (std::initializer_list<int> idx) { double s = 0; for (int i : idx) s += dbPow (b[i]); return powDb (s / (double) idx.size()); };
    auto sum = [&] (std::initializer_list<int> idx) { double s = 0; for (int i : idx) s += dbPow (b[i]); return powDb (s); };
    const float mids = avg ({ 3, 4, 5 });
    r.low   = sum ({ 0, 1 }) - mids;               // 63 + 125 Hz vs the mids
    r.mud   = avg ({ 2, 3 }) - avg ({ 4, 5 });      // 250-500 vs 1-2 kHz
    r.harsh = avg ({ 5, 6 }) - avg ({ 3, 4 });      // 2-4 kHz vs 500 Hz-1 kHz
    r.fizz  = sum ({ 7, 8 }) - avg ({ 5, 6 });      // 8-16 kHz vs 2-4 kHz
    const float crest = o.crestDb.load(), flat = o.flatness.load();
    r.sat = std::clamp ((9.5f - crest) * 1.2f + (flat - 0.2f) * 25.0f, 0.0f, 10.0f);
    r.seconds = o.activeSeconds.load();
    r.enough = r.seconds >= 3.0f;
    const float level = o.levelDb.load();

    auto check = [&] (const char* name) -> Check& { Check c; c.name = name; r.checks.push_back (c); return r.checks.back(); };
    auto grade = [&] (Check& c, float v, float caution, float warn, const char* heard, const char* fix)
    {
        if (! r.enough) return;
        c.lamp = v >= warn ? Lamp::Warn : v >= caution ? Lamp::Caution : Lamp::Ok;
        if (c.lamp != Lamp::Ok) { c.heard = heard; c.fix = fix; }
    };

    auto& gain = check ("GAIN");
    grade (gain, r.sat, 7.0f, 7.6f, "Heavy saturation: it can turn to mush in a dense mix.",
           "Back the amp's Gain off a notch or two. A double-tracked part sounds heavier with less gain than you think.");

    auto& space = check ("SPACE");
    {
        const int stops = o.stops.load(), wet = o.wetStops.load();
        const bool wide = o.stereo.load() && r.enough && o.sideDb.load() > -20.0f;
        const bool tails = stops >= 2 && wet * 2 >= stops;
        if (wide || tails)
        {
            space.lamp = Lamp::Warn;
            space.heard = tails ? "Reverb or delay tails after you stop playing." : "Wide stereo effects (stereo reverb, delay, chorus or doubler).";
            space.fix = tails ? "Turn the amp sim's reverb and delay off and add space on a send instead, so the guitar stays tight and up front."
                              : "Print the guitar dry and centred, and double-track it for width.";
        }
        else if (stops >= 2 || (r.enough && o.stereo.load())) space.lamp = Lamp::Ok;
        else if (r.enough && stops < 2) { space.heard = "Play a few stops (mute the strings) so the Oracle can hear the tails."; }
    }

    auto& lows = check ("LOWS");
    grade (lows, r.low, -5.5f, -3.5f, "Too much low end: it will fight the bass and kick.",
           "Lower the amp's Bass (or Resonance / Depth), or pull the cab mic back from the speaker. LOW CUT takes the rest.");
    auto& mud = check ("MUD");
    grade (mud, r.mud, -3.5f, -2.0f, "Muddy low mids around 250-500 Hz.",
           "Lower the amp's Bass or low-mid EQ, or try a tighter cab / speaker. MUD takes the rest.");
    auto& harsh = check ("HARSH");
    grade (harsh, r.harsh, 5.0f, 6.5f, "Harsh upper mids (2-5 kHz): ear fatigue at volume.",
           "Lower Presence or Treble, or move the cab mic off-axis toward the speaker's edge.");
    if (r.enough && harsh.lamp == Lamp::Ok && r.harsh < -9.0f)
    {
        harsh.lamp = Lamp::Caution;
        harsh.heard = "Dull and dark: it will vanish behind the cymbals and vocals.";
        harsh.fix = "Raise Presence or Treble, or move the cab mic toward the centre of the cone. BITE helps too.";
    }
    auto& fizz = check ("FIZZ");
    grade (fizz, r.fizz, -13.0f, -10.0f, "Fizzy top end (8 kHz and up).",
           "Check the cab is on, then lower Gain or Presence, or try a darker cab or mic. HIGH CUT takes the rest.");

    auto& lvl = check ("LEVEL");
    if (o.clips.load() > 0)
    {
        lvl.lamp = Lamp::Warn;
        lvl.heard = "Clipping going in (" + std::to_string (o.clips.load()) + "x).";
        lvl.fix = "Turn the amp sim's output down until its meter stays out of the red.";
    }
    else if (r.enough)
    {
        lvl.lamp = level < -40.0f ? Lamp::Caution : Lamp::Ok;
        if (lvl.lamp != Lamp::Ok) { lvl.heard = "Very quiet going in."; lvl.fix = "Raise the amp sim's output level: aim for peaks around -12 to -6 dBFS."; }
    }

    auto& noise = check ("NOISE");
    if (o.gapFrames.load() > 0)
    {
        const float gap = o.gapDb.load(), rel = gap - level;
        noise.lamp = (gap > -70.0f && rel > -40.0f) ? Lamp::Warn : (gap > -75.0f && rel > -50.0f) ? Lamp::Caution : Lamp::Ok;
        if (noise.lamp != Lamp::Ok && space.lamp == Lamp::Warn) noise.lamp = Lamp::Unknown;   // that "floor" may be the reverb
        if (noise.lamp != Lamp::Ok && noise.lamp != Lamp::Unknown) { noise.heard = "Hiss or hum between notes."; noise.fix = "Put a noise gate before the amp's gain (most amp sims have one built in)."; }
    }
    return r;
}

// LEARN: Kraken settings from what the Oracle heard. Levels and switches are left alone.
inline Params learnSettings (const OracleFeatures& o, Params p)
{
    const auto r = readOracle (o);
    p.lowCut    = std::clamp (90.0f + (r.low + 8.0f) * 7.0f, 70.0f, 140.0f);
    p.highCut   = std::clamp (13000.0f - (r.fizz + 20.0f) * 330.0f, 7500.0f, 16000.0f);
    p.mud       = std::clamp ((r.mud + 5.5f) * 0.8f + 1.5f, 0.0f, 6.0f);
    p.harshAmount = std::clamp (0.3f + (r.harsh - 3.0f) * 0.08f, 0.15f, 0.8f);
    p.harshFreq = std::clamp (o.harshPeakHz.load(), 2000.0f, 6000.0f);
    p.tameDepth = std::clamp (0.35f + r.sat * 0.03f, 0.35f, 0.7f);
    p.body = r.low < -12.0f ? 1.5f : 0.0f;
    p.bite = r.harsh < -6.0f ? 2.0f : (r.harsh > 6.0f ? -1.0f : 0.5f);
    p.air  = r.fizz < -24.0f ? 1.5f : (r.fizz > -12.0f ? -1.0f : 0.0f);
    p.glue = r.sat < 3.0f ? 0.4f : 0.3f;
    p.lowCutOn = p.highCutOn = p.tameOn = p.harshOn = p.sculptOn = p.glueOn = true;
    p.delta = false;
    return p;
}
} // namespace kraken
