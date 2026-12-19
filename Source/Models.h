#pragma once
#include <cstdint>
#include <vector>

namespace tube
{
enum class CtlKind { Knob, Slider, Switch, Select };

/** One control on an amp's front panel. Ids map to the shared parameter pool:
    k1..k10 knobs, f1..f5 frequency knobs, s1..s10 sliders, w1..w6 switches, sel selector. */
struct ControlSpec
{
    CtlKind kind;
    const char* id;
    const char* label;
    const char* items = "";     // Select: "a|b|c"
    const char* freqId = "";    // Slider: optional sweep-frequency knob shown above (semi-parametric EQ)
};

struct AmpSpec
{
    const char* name;
    const char* brand;
    uint32_t bg, panel, accent, text;
    std::vector<ControlSpec> controls;
};

constexpr int kNumAmps = 7;

inline const AmpSpec& ampSpec (int i)
{
    using K = CtlKind;
    static const std::vector<AmpSpec> specs = {
        { "M-Pulse 600 style", "MESA-STYLE  |  SIMUL-STATE BASS", 0xff101010, 0xff1c1c1c, 0xffd9d9d9, 0xfff4f4f4,
          { { K::Knob, "k1", "GAIN" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" }, { K::Knob, "k5", "TREBLE" },
            { K::Knob, "k8", "THRESHOLD" }, { K::Knob, "k9", "RATIO" }, { K::Knob, "k2", "SOLO" }, { K::Knob, "k7", "MASTER" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w4", "EQ" }, { K::Switch, "w5", "COMP" }, { K::Switch, "w6", "SOLO" },
            { K::Slider, "s1", "BAND 1", "", "f1" }, { K::Slider, "s2", "BAND 2", "", "f2" }, { K::Slider, "s3", "BAND 3", "", "f3" },
            { K::Slider, "s4", "BAND 4", "", "f4" }, { K::Slider, "s5", "BAND 5", "", "f5" } } },

        { "WalkAbout style", "MESA-STYLE  |  SIMUL-STATE BASS", 0xff101010, 0xff202020, 0xffb9b9b9, 0xfff4f4f4,
          { { K::Knob, "k1", "GAIN" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" }, { K::Knob, "k5", "TREBLE" },
            { K::Knob, "dilevel", "DI LEVEL" }, { K::Knob, "k7", "MASTER" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w4", "EQ" },
            { K::Slider, "s1", "LOW", "", "f1" }, { K::Slider, "s2", "MID", "", "f2" }, { K::Slider, "s3", "HIGH", "", "f3" } } },

        { "M9 Carbine style", "MESA-STYLE  |  TRANS-CLASS BASS", 0xff0e0e0e, 0xff191919, 0xffe8a33d, 0xfff4efe4,
          { { K::Knob, "k1", "GAIN" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" }, { K::Knob, "k5", "TREBLE" },
            { K::Knob, "k8", "THRESHOLD" }, { K::Knob, "k9", "RATIO" }, { K::Knob, "k7", "MASTER" },
            { K::Select, "sel", "VOICE", "Bypass|Voice 1|Voice 2|Voice 3|Voice 4" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w2", "DEEP" }, { K::Switch, "w4", "9-BAND EQ" }, { K::Switch, "w5", "COMP" },
            { K::Slider, "s1", "33" }, { K::Slider, "s2", "66" }, { K::Slider, "s3", "132" }, { K::Slider, "s4", "264" },
            { K::Slider, "s5", "528" }, { K::Slider, "s6", "1.1k" }, { K::Slider, "s7", "2.1k" }, { K::Slider, "s8", "4.2k" },
            { K::Slider, "s9", "8.4k" } } },

        { "LH500 style", "HARTKE-STYLE  |  TUBE PREAMP", 0xff0d0d0d, 0xff181818, 0xffd4202a, 0xfff2f2f2,
          { { K::Knob, "k2", "VOLUME" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" }, { K::Knob, "k5", "TREBLE" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w3", "BRIGHT" }, { K::Switch, "w5", "LIMITER" } } },

        { "HA3500 style", "HARTKE-STYLE  |  TUBE / SOLID STATE", 0xff8d8f92, 0xffb9bbbe, 0xffc8102e, 0xff111111,
          { { K::Knob, "k1", "PRE-AMP A  TUBE" }, { K::Knob, "k2", "PRE-AMP B  SOLID STATE" }, { K::Knob, "k8", "COMPRESSION" },
            { K::Knob, "k9", "CONTOUR LOW" }, { K::Knob, "k10", "CONTOUR HIGH" }, { K::Knob, "k7", "MASTER" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w4", "EQ IN" },
            { K::Slider, "s1", "30" }, { K::Slider, "s2", "64" }, { K::Slider, "s3", "125" }, { K::Slider, "s4", "250" },
            { K::Slider, "s5", "500" }, { K::Slider, "s6", "1k" }, { K::Slider, "s7", "2k" }, { K::Slider, "s8", "3k" },
            { K::Slider, "s9", "5k" }, { K::Slider, "s10", "8k" } } },

        { "Shuttle 6.0 style", "GENZ BENZ-STYLE  |  TUBE PREAMP, CLASS D", 0xff17181b, 0xff25272c, 0xffe07a1f, 0xfff0f0f0,
          { { K::Knob, "k1", "GAIN" }, { K::Knob, "k2", "VOLUME" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" },
            { K::Knob, "k6", "MID FREQ" }, { K::Knob, "k5", "TREBLE" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w2", "LF BOOST" }, { K::Switch, "w3", "MID SCOOP" },
            { K::Switch, "w5", "HF ATTACK" }, { K::Switch, "w6", "MUTE" } } },

        { "Streamliner 900 style", "GENZ BENZ-STYLE  |  ALL-TUBE PREAMP", 0xff1a1510, 0xff2a2218, 0xffd9c27a, 0xfff2e8cc,
          { { K::Knob, "k1", "GAIN" }, { K::Knob, "k2", "VOLUME" }, { K::Knob, "k3", "BASS" }, { K::Knob, "k4", "MID" },
            { K::Select, "sel", "MID FREQ", "220 Hz|600 Hz|2.5 kHz" }, { K::Knob, "k5", "TREBLE" }, { K::Knob, "k7", "MASTER" },
            { K::Switch, "w1", "ACTIVE INPUT" }, { K::Switch, "w5", "HI GAIN" }, { K::Switch, "w6", "MUTE" } } },
    };
    return specs[(size_t) (i < 0 ? 0 : i >= kNumAmps ? kNumAmps - 1 : i)];
}
} // namespace tube
