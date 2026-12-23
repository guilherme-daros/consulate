#ifndef CONSULATE_DEMO_USB_MSC_MIDI_TUNE_HPP
#define CONSULATE_DEMO_USB_MSC_MIDI_TUNE_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "rp2040/usb/MidiProtocol.hpp"

// An original chiptune (lead, arpeggio, bass and drums) and a non-blocking player for it.
// The song is built at compile time: the melody is written out, the other voices follow from each bar's chord.

namespace tune {

inline constexpr std::size_t kTicksPerBar = 16u;  // a tick is a sixteenth note
inline constexpr std::size_t kBars = 34u;
inline constexpr std::size_t kTicks = kBars * kTicksPerBar;

enum Voice : std::size_t { kLead, kArp, kBass, kDrum, kCymbal, kVoices };

// A note starting on some tick: MIDI note number (0 = nothing starts) and length in ticks.
struct Note {
  std::uint8_t key = 0u;
  std::uint8_t ticks = 0u;
};

using Score = std::array<std::array<Note, kTicks>, kVoices>;

namespace detail {

enum class Section : std::uint8_t { Intro, Verse, Chorus, Bridge, Outro };

struct Bar {
  Section section;
  std::uint8_t root;   // bass note of the chord
  std::uint8_t third;  // 3 = minor, 4 = major
};

inline constexpr auto kForm = [] {
  using enum Section;
  return std::to_array<Bar>({
      // intro
      {Intro, 45, 3},
      {Intro, 41, 4},
      {Intro, 48, 4},
      {Intro, 43, 4},
      // verse
      {Verse, 45, 3},
      {Verse, 41, 4},
      {Verse, 48, 4},
      {Verse, 43, 4},
      {Verse, 45, 3},
      {Verse, 41, 4},
      {Verse, 43, 4},
      {Verse, 40, 4},
      // chorus
      {Chorus, 48, 4},
      {Chorus, 43, 4},
      {Chorus, 45, 3},
      {Chorus, 41, 4},
      {Chorus, 48, 4},
      {Chorus, 43, 4},
      {Chorus, 41, 4},
      {Chorus, 43, 4},
      // bridge
      {Bridge, 38, 3},
      {Bridge, 45, 3},
      {Bridge, 38, 3},
      {Bridge, 40, 4},
      // chorus again
      {Chorus, 48, 4},
      {Chorus, 43, 4},
      {Chorus, 45, 3},
      {Chorus, 41, 4},
      {Chorus, 48, 4},
      {Chorus, 43, 4},
      {Chorus, 41, 4},
      {Chorus, 43, 4},
      // outro
      {Outro, 41, 4},
      {Outro, 48, 4},
  });
}();
static_assert(kForm.size() == kBars);

// Melody, as {note, length}; 0 is a rest.
inline constexpr auto kVerse = std::to_array<Note>({
    {76, 4}, {72, 2}, {69, 2}, {72, 4}, {76, 4},           // Am
    {77, 6}, {76, 2}, {72, 8},                             // F
    {79, 4}, {76, 2}, {72, 2}, {76, 4}, {79, 4},           // C
    {74, 6}, {72, 2}, {71, 8},                             // G
    {76, 2}, {76, 2}, {81, 4}, {79, 2}, {76, 2}, {72, 4},  // Am
    {77, 4}, {81, 4}, {79, 2}, {77, 2}, {76, 4},           // F
    {74, 2}, {76, 2}, {77, 4}, {74, 4}, {79, 4},           // G
    {80, 8}, {76, 4}, {0, 4},                              // E
});

inline constexpr auto kChorus = std::to_array<Note>({
    {84, 6}, {83, 2}, {79, 4}, {76, 4},                    // C
    {83, 6}, {81, 2}, {79, 4}, {74, 4},                    // G
    {81, 4}, {84, 4}, {83, 2}, {81, 2}, {76, 4},           // Am
    {77, 2}, {81, 2}, {84, 8}, {81, 4},                    // F
    {79, 4}, {84, 4}, {88, 6}, {86, 2},                    // C
    {86, 4}, {83, 4}, {79, 8},                             // G
    {81, 2}, {84, 2}, {81, 2}, {77, 2}, {84, 4}, {81, 4},  // F
    {83, 4}, {86, 4}, {83, 2}, {79, 2}, {74, 4},           // G
});

inline constexpr auto kBridge = std::to_array<Note>({
    {74, 8},
    {77, 8},  // Dm
    {76, 8},
    {72, 8},  // Am
    {74, 4},
    {77, 4},
    {81, 8},  // Dm
    {80, 4},
    {83, 4},
    {88, 8},  // E
});

inline constexpr auto kOutro = std::to_array<Note>({
    {81, 4},
    {84, 4},
    {81, 4},
    {86, 4},   // F
    {84, 16},  // C
});

template <std::size_t N>
consteval std::size_t ticks_in(const std::array<Note, N>& phrase) {
  auto total = std::size_t{0u};
  for (const auto& note : phrase) {
    total += note.ticks;
  }
  return total;
}

static_assert(ticks_in(kVerse) == 8u * kTicksPerBar);
static_assert(ticks_in(kChorus) == 8u * kTicksPerBar);
static_assert(ticks_in(kBridge) == 4u * kTicksPerBar);
static_assert(ticks_in(kOutro) == 2u * kTicksPerBar);

consteval Score build() {
  auto score = Score{};

  const auto melody = [&](const auto& phrase, std::size_t first_bar) {
    auto tick = first_bar * kTicksPerBar;
    for (const auto& note : phrase) {
      if (note.key != 0u) {
        score[kLead][tick] = note;
      }
      tick += note.ticks;
    }
  };
  melody(kVerse, 4u);
  melody(kChorus, 12u);
  melody(kBridge, 20u);
  melody(kChorus, 24u);
  melody(kOutro, 32u);

  constexpr std::uint8_t kKick = 36u;
  constexpr std::uint8_t kSnare = 38u;
  constexpr std::uint8_t kHat = 42u;
  constexpr std::uint8_t kCrash = 49u;

  for (auto bar = std::size_t{0u}; bar < kBars; ++bar) {
    const auto& [section, root, third] = kForm[bar];
    const auto first = bar * kTicksPerBar;
    const auto last_bar = bar + 1u == kBars;
    const auto arp = std::array<int, 4>{0, third, 7, 12};
    const auto walk = std::array<int, 8>{0, 0, 12, 0, 7, 0, 12, 7};

    const auto put = [&](Voice voice, std::size_t pos, int key, std::size_t ticks) {
      score[voice][first + pos] = {static_cast<std::uint8_t>(key), static_cast<std::uint8_t>(ticks)};
    };

    // Arpeggio: sixteenths in the intro and chorus, eighths in the verse, quarters in the bridge.
    if (!last_bar) {
      const auto step = section == Section::Verse ? 2u : section == Section::Bridge ? 4u : 1u;
      for (auto pos = 0u; pos < kTicksPerBar; pos += step) {
        put(kArp, pos, root + 24 + arp[(pos / step) % arp.size()], step);
      }
    }

    // Bass: eighths under the verse and chorus, one long note elsewhere.
    if (section == Section::Verse || section == Section::Chorus) {
      for (auto pos = 0u; pos < kTicksPerBar; pos += 2u) {
        const auto jump = section == Section::Verse ? ((pos % 4u) == 0u ? 0 : 12) : walk[pos / 2u];
        put(kBass, pos, root + jump, 2u);
      }
    } else if (bar >= 2u) {
      put(kBass, 0u, root, kTicksPerBar);
    }

    // Drums.
    if (section == Section::Verse || section == Section::Chorus) {
      for (const auto pos : {0u, 8u, 10u}) {
        put(kDrum, pos, kKick, 1u);
      }
      for (const auto pos : {4u, 12u}) {
        put(kDrum, pos, kSnare, 1u);
      }
      for (auto pos = 0u; pos < kTicksPerBar; pos += 2u) {
        put(kCymbal, pos, kHat, 1u);
      }
      if (bar == 12u || bar == 24u) {
        put(kCymbal, 0u, kCrash, 4u);
      }
    } else if (bar == 3u || bar == 23u) {  // fill into the next section
      for (auto pos = 8u; pos < kTicksPerBar; ++pos) {
        put(kDrum, pos, kSnare, 1u);
      }
    } else if (last_bar) {
      put(kDrum, 0u, kKick, 1u);
      put(kCymbal, 0u, kCrash, kTicksPerBar);
    } else if (bar >= 2u) {
      put(kDrum, 0u, kKick, 1u);
      for (auto pos = 0u; pos < kTicksPerBar; pos += 4u) {
        put(kCymbal, pos, kHat, 1u);
      }
    }
  }
  return score;
}

}  // namespace detail

inline constexpr Score kScore = detail::build();

class Player {
 public:
  // MIDI channels (0-based; 9 is the General MIDI drum channel) and velocities, per voice.
  static constexpr auto kChannels = std::array<std::uint8_t, kVoices>{1u, 3u, 2u, 9u, 9u};
  static constexpr auto kVelocities = std::array<std::uint8_t, kVoices>{110u, 55u, 85u, 100u, 60u};
  static constexpr std::uint64_t kTickUs = 105'000u;  // about 143 BPM
  static constexpr std::uint64_t kGapUs = 20'000u;    // silence before the next tick, so repeats are heard apart

  [[nodiscard]] bool playing() const noexcept { return playing_; }

  void start(std::uint64_t now_us) noexcept {
    stop();
    // General MIDI programs: 80 = square lead, 11 = vibraphone, 38 = synth bass.
    push(rp2040::usb::MidiEventPacket::program_change(kChannels[kLead], 80u));
    push(rp2040::usb::MidiEventPacket::program_change(kChannels[kArp], 11u));
    push(rp2040::usb::MidiEventPacket::program_change(kChannels[kBass], 38u));
    tick_ = 0u;
    next_us_ = now_us;
    ticking_ = false;
    playing_ = true;
  }

  void stop() noexcept {
    for (auto voice = std::size_t{0u}; voice < kVoices; ++voice) {
      release(voice);
    }
    playing_ = false;
  }

  // Call from the main loop. `send` returns false when the packet could not be queued; it is retried on the next call.
  void step(std::uint64_t now_us, auto&& send) noexcept {
    if (!flush(send) || !playing_) {
      return;
    }
    if (ticking_ && now_us >= next_us_ - kGapUs) {
      // Shortly before the next tick: end the notes that run out there.
      ticking_ = false;
      for (auto voice = std::size_t{0u}; voice < kVoices; ++voice) {
        if (sounding_[voice] != 0u && --remaining_[voice] == 0u) {
          release(voice);
        }
      }
    } else if (!ticking_ && now_us >= next_us_) {
      if (tick_ == kTicks) {
        playing_ = false;
        return;
      }
      for (auto voice = std::size_t{0u}; voice < kVoices; ++voice) {
        const auto note = kScore[voice][tick_];
        if (note.key != 0u) {
          release(voice);
          push(rp2040::usb::MidiEventPacket::note_on(kChannels[voice], note.key, kVelocities[voice]));
          sounding_[voice] = note.key;
          remaining_[voice] = note.ticks;
        }
      }
      ++tick_;
      next_us_ += kTickUs;
      ticking_ = true;
    }
    (void)flush(send);
  }

 private:
  void push(const rp2040::usb::MidiEventPacket& packet) noexcept {
    if (count_ < queue_.size()) {
      queue_[count_++] = packet;
    }
  }

  // Queues a NoteOff for whatever the voice is sounding.
  void release(std::size_t voice) noexcept {
    if (sounding_[voice] != 0u) {
      push(rp2040::usb::MidiEventPacket::note_off(kChannels[voice], sounding_[voice]));
      sounding_[voice] = 0u;
    }
  }

  [[nodiscard]] bool flush(auto&& send) noexcept {
    while (sent_ < count_) {
      if (!send(queue_[sent_])) {
        return false;
      }
      ++sent_;
    }
    sent_ = 0u;
    count_ = 0u;
    return true;
  }

  std::array<rp2040::usb::MidiEventPacket, 16> queue_{};
  std::array<std::uint8_t, kVoices> sounding_{};
  std::array<std::uint8_t, kVoices> remaining_{};
  std::size_t count_ = 0u;
  std::size_t sent_ = 0u;
  std::size_t tick_ = 0u;
  std::uint64_t next_us_ = 0u;
  bool ticking_ = false;  // a tick is under way and its note ends are still due
  bool playing_ = false;
};

}  // namespace tune

#endif
