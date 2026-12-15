
#define ALLEGRO_NO_MAGIC_MAIN
#include "../src/alleg/midipad.hpp"
#include "../src/alleg/stream.hpp"
#include "../src/alleg/util.hpp"
#include "../src/core/factory.hpp"
#include "../src/core/graph.hpp"
#include "../src/core/saw.hpp"
#include "../src/core/sum.hpp"
#include "../src/core/polyphony.hpp"
#include "../src/core/dimmer.hpp"
#include <allegro5/allegro.h>
#include <allegro5/allegro_audio.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <list>
#include <string>
#include <utility>
#include <random>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cassert>

namespace Scarf = ScarfSparrow;


static std::array<std::string_view,12> const note_names = {{
  "C", "C#", "D", "D#", "E", "F",
  "F#", "G", "G#", "A", "A#", "B"
}};


class BarNode : public Scarf::Node
{
public:
  struct Result
  {
    unsigned long attempts = 0;
    unsigned long correct = 0;
  };

private:
  struct Note
  {
    unsigned long deadline;
    short note;
  };
  std::mt19937 twister;
  std::uniform_int_distribution<> distro{0,11};
  std::uniform_int_distribution<> timespans{0,500};
  std::list<Note> next_notes;
  unsigned long clock = 0;
  bool verbose = true;
  static constexpr unsigned max_notes = 16;
  Result grade;
  // TODO: this class with a basic window
public:
  BarNode()
  {
    std::random_device dev;
    twister.seed(dev());
  }
  unsigned countInputs() const noexcept override { return 1; }
  Scarf::PortInfo describeInput(unsigned i) const noexcept override
  {
    return i < 1 ? Scarf::PortInfo{Scarf::PortType::MIDI} : Scarf::PortInfo{};
  }
  unsigned countOutputs() const noexcept override
  {
    return 1;
  }
  Scarf::PortInfo describeOutput(unsigned i) const noexcept override
  {
    return i < 1 ? Scarf::PortInfo{Scarf::PortType::MIDI} : Scarf::PortInfo{};
  }
  Scarf::NodeEndMark endOfOutput() const noexcept override
  {
    return Scarf::NodeEndMark::Unknown;
  }
protected:
  unsigned do_run(std::vector<Scarf::PortInput> const& inputs, std::vector<Scarf::PortOutput> const& outputs,
    Scarf::SampleInfo const& info) noexcept override
  {
    auto& output = outputs.front();
    std::fill(output.begin(), output.end(), 0);
    auto const& input = inputs.front();
    for (unsigned i = 0; i < input.size(); ++i)
    {
      auto x = input[i];
      if (x == 0)
        continue;
      auto value = static_cast<int>(x&255u);
      // Compare to next note.
      if (next_notes.empty())
        continue;
      auto& front = next_notes.front();
      if ((value - front.note) % 12 == 0)
      {
        output[i] = x;
        grade.correct += 1;
        grade.attempts += 1;
        next_notes.pop_front();
      }
      else if ((i + clock) - front.deadline < std::numeric_limits<long>::max())
      {
        // Note expired.
        grade.attempts += 1;
        next_notes.pop_front();
      }
    }
    backfill(info, input.size());
  }
private:
  void backfill(Scarf::SampleInfo const& info, std::size_t samples)
  {
    // Clear out old notes.
    clock += samples;
    auto const it = std::remove_if(next_notes.begin(), next_notes.end(), [clock=this->clock](Note const& note) {
      bool const cancel = (clock - note.deadline) < std::numeric_limits<long>::max();
      if (cancel)
        std::cerr << "{cancelled " << note_names.at(note.note) << '}' << std::endl;
      return cancel;
    });
    std::size_t const old_size = next_notes.size();
    next_notes.erase(it, next_notes.end());
    grade.attempts += (next_notes.size() - old_size);
    unsigned long next_deadline = clock + info.hz;
    // Ensure new notes follow existing notes.
    if (!next_notes.empty())
    {
      unsigned long const suffix = next_notes.back().deadline;
      if (suffix - next_deadline < std::numeric_limits<long>::max())
        next_deadline = suffix;
    }
    for (std::size_t i = next_notes.size(); i < max_notes; ++i)
    {
      auto const raw_note = distro(twister);
      auto const raw_delay = timespans(twister);
      auto const delay = raw_delay * info.hz / 100;
      next_deadline += delay;
      next_notes.emplace_back(Note{ next_deadline, static_cast<short>(raw_note) });
      if (verbose)
        std::cerr << "note " << note_names.at(raw_note) << std::endl;
    }
  }
};

int main(int argc, char **argv)
{
  constexpr unsigned batch_size = 512;
  constexpr unsigned concurrency = 8;
  constexpr unsigned batch_lag = 4;
  std::string device_name;
  bool mono_mode = false;
  for (int argi = 1; argi < argc; ++argi)
  {
    if (argv[argi][0] == '-')
    {
      if (std::strcmp(argv[argi], "--mono") == 0)
        mono_mode = true;
    }
    else if (device_name.empty())
      device_name = argv[argi];
  }
  if (device_name.empty())
  {
    std::cerr << "usage: scarfsparrow_ex_notes (device_name)" << std::endl;
    return EXIT_FAILURE;
  }

  al_init();
  Scarf::Uninstaller uninit;
  if (!al_install_audio())
  {
    std::cerr << "Failed to install audio." << std::endl;
    return EXIT_FAILURE;
  }

  auto pad = std::make_unique<Scarf::MidiPadNode>(device_name, batch_size);

  auto const q = Scarf::util_makeEventQueue();
  assert(q);
  Scarf::Graph graph;
  auto stream = std::make_unique<Scarf::AllegroStreamNode>(batch_lag, batch_size);
  if (!stream)
  {
    std::cerr << "Failed to create audio stream." << std::endl;
    return EXIT_FAILURE;
  }
  al_register_event_source(q.get(), al_get_audio_stream_event_source(stream->get()));

  // Make the voice.
  al_reserve_samples(0);
  al_attach_audio_stream_to_mixer(stream->get(), al_get_default_mixer());


  // Make the graph.
  graph.addNode(std::move(pad), "pad");
  graph.addNode(std::make_unique<BarNode>(), "barrier");
  graph.addNode(std::make_unique<Scarf::SawNode>(), "saw");
  graph.addNode(std::make_unique<Scarf::DimmerNode>(1.0f/concurrency, 0.f, mono_mode), "dimmer");
  auto const stream_ptr = stream->get();
  graph.addNode(std::move(stream), "al_out");
  graph.connect({"pad", 0}, {"barrier",0});
  graph.connect({"barrier", 0}, {"saw",0});
  graph.connect({"saw", 0}, {"dimmer",0});
  graph.connect({"pad", 1}, {"dimmer",1});
  graph.connect({"dimmer", 0}, {"al_out",0});
  graph.connect({"dimmer", 0}, {"al_out",1});
  if (!graph.start(batch_size))
  {
    std::cerr << "Failed to start graph." << std::endl;
    return EXIT_FAILURE;
  }

  // Event loop.
  Scarf::util_runEventQueue(graph, q.get(), stream_ptr);
  std::cerr << "Done." << std::endl;
  return EXIT_SUCCESS;

}
