#pragma once
// Turns the settings of the microphones into a response for the Player, in small
// portions on the audio thread. Follows "responseSteps" 6 to 14 and "twoMicrophones"
// in research/specs/cab.json.
//
// All buffers are allocated in prepare(). begin() takes a copy of the settings; from
// then on every call of advance() does an equal share of the work, at most 1/32.
// What a microphone hears is kept, so turning a dial of one microphone does not
// calculate the other one again.

#include "Fourier.h"
#include "Model.h"
#include "Motor.h"
#include "Player.h"

#include <array>

namespace mr::cab
{
// Everything one response depends on.
struct Setup
{
    int source = 0;             // which driver in which box, or a point
    int microphone = 0;
    double position = 0.0;      // 0 centre, 1 rim of the cone
    double distance = 0.05;     // from the grille, or from a point source, metres
    double angle = 0.0;         // radians
    double reflections = 0.0;   // 0.5 is the natural level of the room
    double pressure = -1.0;     // share of pressure in the pattern instead of the microphone's own; below 0 keeps that
    double damping = 10.0;      // of the amplifier
    double horn = -100.0;       // dB; -30 and less is off
    double late = 0.0;          // seconds after the other microphone
    bool angled = false;        // the front leans back by nine degrees
    bool close = false;         // with everything Capsule says about the microphone

    // Extra colour in dB, added to the minimum-phase part: the switches of a microphone
    // or the tone correction of a stored voice.
    double (*colour) (double hz, int setting) noexcept = nullptr;
    int setting = 0;

    bool operator== (const Setup&) const = default;
};

// One or two microphones, each in front of one or two types of driver.
struct Scene
{
    static constexpr int kParts = 4;
    std::array<Setup, kParts> part {};  // microphone 1: 0 and 1; microphone 2: 2 and 3
    int drivers = 1;                    // 2: equal parts of both driver types
    bool second = false;                // microphone 2 is on
    bool invert = false;                // microphone 2 is turned over
    double blend = 0.0;                 // share of microphone 2
    double spread = 0.0;                // 1: microphone 1 left, microphone 2 right
    double room = 0.0;                  // 1: what comes back from the whole room together, see makeRoom()
    double trim = 1.0;                  // of the block, on everything
    Give give {};                       // what follows the level is no part of the response, see Motor.h

    bool uses (int i) const noexcept { return i % 2 < drivers && (i < 2 || second); }
    bool wide() const noexcept { return (second && spread > 0.0) || room > 0.0; } // the right side has a response of its own
    bool operator== (const Scene&) const = default;
};

class Builder
{
public:
    // Allocates. `length`: samples of a response, a multiple of `block`. Sources are prepared by the caller.
    void prepare (const Grid&, const std::vector<Source>& sources, int block, int length);

    void begin (const Scene&, Kernel& target) noexcept;
    bool advance() noexcept;            // true when the kernel is complete
    void finish() noexcept { while (busy() && ! advance()) {} }
    bool busy() const noexcept { return step_ < steps_.size(); }

    static constexpr int kCentres = 19; // third-octave bands that set the level, and their centres in Hz
    static constexpr double kBand[kCentres] { 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000 };

private:
    static constexpr int kRun = 64;     // bins or samples handled together

    enum class Op { respond, mirror, open, pass, fold, separate, gather, close, cut, store };
    struct Step { Op op; int part, index, items; double cost; };

    // Something that arrives after the direct sound.
    struct Echo
    {
        enum class Path { edge, driver, back, wall, port, fold, horn, rim, rimOnAxis, late, basket } path;
        double delay, gain;
        double side = 0.0;              // sine of the angle under which another driver is heard
        double corner = 0.0;            // of its low-pass, Hz
        double lift = 0.0;              // square of its proximity effect at 1 Hz
        double re[kRun], im[kRun];      // turn of the phase from the first bin of a run to the others
    };

    struct Part
    {
        Setup setup;
        bool valid = false;
        std::vector<float> samples;
        double gainRe[kCentres + 1], gainIm[kCentres + 1]; // at the centres of the bands
        double level = 1.0;
    };

    struct Curve
    {
        int points = 0;
        double x[40], y[40], slope[41]; // logarithms: of the frequency, of the magnitude
        void set (const Microphone&) noexcept;
        double at (double logHz, int& segment) const noexcept;
    };

    void add (Op op, int part, int index, int items, double cost) noexcept;
    void transformSteps (int part, int firstBuffer) noexcept;
    void perform (const Step&, int from, int to) noexcept;

    void place (const Setup&) noexcept;
    Echo& echo (Echo::Path, double delay, double gain) noexcept;
    void turn (const Echo&, int run, double* re, double* im) const noexcept;
    void respond (int run) noexcept;
    void gather (bool horn, int from, int to, double late) noexcept;
    void prepareBand();
    void makeRoom();
    std::vector<double>& magnitude (bool horn) noexcept { return ! mirrored_.empty() ? mirrored_ : horn ? hornLog_ : log_; }
    void cut (Part&, int buffer, int run) noexcept;
    void weigh() noexcept;
    void store (int item) noexcept;

    const Grid* grid_ = nullptr;
    const std::vector<Source>* sources_ = nullptr;
    const DiscTable* disc_ = nullptr;
    RealFft<double> fft_;
    KernelWriter writer_;
    int block_ = 64, length_ = 2048;

    std::array<Part, Scene::kParts> parts_;
    Scene scene_;
    Kernel* target_ = nullptr;

    std::vector<Step> steps_;
    size_t step_ = 0;
    int item_ = 0;
    double share_ = 0.0, credit_ = 0.0;

    // The part being calculated: geometry of its microphone and the sums per bin.
    struct Place
    {
        const Source* source = nullptr;
        const Microphone* microphone = nullptr;
        double damping, distance, radius, across, sine;     // across: from the centre of the cone to the microphone
        double omni, gradient, normal;                      // squares: pattern at this angle
        double publishedGradient;                           // the same at the distance of the published curve
        double side, hornSide;                              // half the acoustic size times the sine of the angle of incidence
        double (*colour) (double, int) noexcept;
        const Capsule* capsule;                             // nullptr without Setup::close
        double close;                                       // 1 near the source, 0 where the maker measured
        double shy;                                         // dB lost at the top at this angle
        int setting;
        bool plain;                                         // 0 dB at every frequency: the ideal microphone in free air
    } place_ {};
    Curve curve_;
    std::array<Echo, 32> echoes_;
    int numEchoes_ = 0;
    bool horn_ = false;
    std::vector<double> log_, phase_, sumRe_, sumIm_;       // minimum-phase part; arrivals
    std::vector<double> hornLog_, hornRe_, hornIm_;
    std::vector<double> outRe_, outIm_;
    // Above 48 kHz only, see prepareBand().
    int mirror_ = 0;                                        // bin of half the lower rate
    std::vector<double> mirrored_, bandLog_, bandPhase_;
    std::vector<double> bufferRe_[2], bufferIm_[2];
    std::vector<double> fade_;
    double spinRe_[kCentres + 1], spinIm_[kCentres + 1], phaseRe_[kCentres + 1], phaseIm_[kCentres + 1];
    double weight_[2][Scene::kParts] {};                    // of each part in the left and right response
    std::vector<float> piece_;
    std::vector<float> room_[2];                            // left and right, as loud as a response
    double roomGain_ = 0.0;
};
} // namespace mr::cab
