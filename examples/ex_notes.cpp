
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
#include <allegro5/allegro_primitives.h>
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


struct DisplayClosure
{
  void operator()(ALLEGRO_DISPLAY* disp) noexcept
  {
    if (disp)
      al_destroy_display(disp);
  }
};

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
  unsigned hz = 8000;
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

  std::list<Note> const& currentNotes() const noexcept
  {
    return next_notes;
  }
  double x(Note const& note) const noexcept
  {
    return static_cast<double>(static_cast<long>(note.deadline - clock)) / hz;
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
      else if ((x >> 12) != 9)
      {
        output[i] = x;
        continue;
      }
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
    return static_cast<unsigned>(output.size());
  }
private:
  void backfill(Scarf::SampleInfo const& info, std::size_t samples)
  {
    // Clear out old notes.
    hz = (info.hz ? info.hz : 1);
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
      auto const raw_delay = timespans(twister) + 25;
      auto const delay = raw_delay * info.hz / 100;
      next_deadline += delay;
      next_notes.emplace_back(Note{ next_deadline, static_cast<short>(raw_note) });
      if (verbose)
        std::cerr << "note " << note_names.at(raw_note) << std::endl;
    }
  }
};

enum class Marker : signed char
{
  None = -2,
  Flat = -1,
  Natural = 0,
  Sharp = +1
};

static constexpr int marker_apply(int note, Marker mark) noexcept
{
  return (static_cast<unsigned>(mark) & 1) ? static_cast<int>(mark) + note : note;
}

struct Positional
{
  int staff_gap = 0;
  Marker mark = {};
};

struct Key
{
  int home = 0;
  std::array<Marker, 7> sig = {};
  static constexpr std::array<unsigned char, 7> Naturals = {{0,2,4,5,7,9,11}};
  Marker lean = Marker::Sharp;
  Positional point(int note) noexcept;
};

Positional Key::point(int full_note) noexcept
{
  int distance = 2;
  int const note = full_note%12;
  int const octave = full_note/12 - home/12;
  Positional out;
  for (std::size_t i = 0; i < Naturals.size(); ++i)
  {
    int const renote = marker_apply(Naturals[i], sig[i]);
    int const oldnote = Naturals[i];
    int const step_distance = note - oldnote;
    if (note == renote)
    {
      out.staff_gap = static_cast<int>(i) - 2 + 7*octave;
      out.mark = Marker::None;
      return out;
    }
    else if (std::abs(step_distance) < distance)
    {
      distance = step_distance;
      out.staff_gap = static_cast<int>(i) - 2 + 7*octave;
      out.mark = static_cast<Marker>(step_distance);
    }
  }
  return out;
}

void redraw_marker(Marker mark, float x_pos, float y_pos, float scale)
{
  auto const blue = al_map_rgb(0, 0, 127);
  auto const half = 0.5f * scale;
  auto const threeq = 0.75f * scale;
  switch (mark)
  {
  case Marker::Sharp:
    al_draw_line(x_pos - threeq, y_pos - 0.5f*half, x_pos, y_pos - 0.5f*half, blue, 2);
    al_draw_line(x_pos - threeq, y_pos + 0.5f*half, x_pos, y_pos + 0.5f*half, blue, 2);
    al_draw_line(x_pos - 0.5f*threeq, y_pos - threeq, x_pos - 0.75f*threeq, y_pos + threeq, blue, 2);
    al_draw_line(x_pos - 0.25f*threeq, y_pos - threeq, x_pos - 0.5f*threeq, y_pos + threeq, blue, 2);
    break;
  default:
    return;
  }
}

void redraw_window(ALLEGRO_DISPLAY* win, BarNode* bar_ptr)
{
  ALLEGRO_BITMAP* const back = al_get_backbuffer(win);
  if (!back)
    return;
  al_set_target_backbuffer(win);
  al_clear_to_color(al_map_rgb(191, 191, 191));
  int const width = al_get_bitmap_width(back);
  int const height = al_get_bitmap_height(back);
  float const bar_mark = static_cast<float>(std::min<int>(width / 5, 100));
  auto const black = al_map_rgb(0, 0, 0);
  al_draw_line(bar_mark, 0, bar_mark, height, black, 2);
  Key key_of_c;

  // Draw the staff.
  auto const staff_height = height / 11.0f;
  auto const note_height = 0.75 * staff_height;
  for (int i = 0; i < 5; ++i)
  {
    auto const staff_mark = 0.5f * height + (2.0f - i)*staff_height;
    al_draw_line(0, staff_mark, width, staff_mark, black, 1);
  }

  // Draw the notes.
  auto const note_width = note_height*1.125f;
  for (auto const& notes : bar_ptr->currentNotes())
  {
    auto const prepos = key_of_c.point(notes.note);
    auto const x_pos = bar_ptr->x(notes) * staff_height * 2.0f + bar_mark;
    auto const y_pos = 0.5f * height + (2.0f - prepos.staff_gap * 0.5f)*staff_height;
    float real_staff = y_pos;
    if (prepos.staff_gap % 2 != 0)
    {
      real_staff += ((y_pos > 0.5f * height) ? -0.5f : 0.5f)*staff_height;
    }
    al_draw_rectangle(x_pos - 0.5f*note_width, static_cast<float>(y_pos) - 0.5f*note_height,
      x_pos + 0.5f*note_width, static_cast<float>(y_pos) + 0.5f*note_height, black, 4);
    al_draw_line(x_pos - 0.75f*note_width, real_staff, x_pos + 0.75f*note_width, real_staff, black, 1);
    redraw_marker(prepos.mark, x_pos - 0.75f*note_width, y_pos, staff_height);
  }

  al_flip_display();
}

int remain(int argc, char **argv)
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
  if (!al_init_primitives_addon())
  {
    std::cerr << "Failed to install primitives." << std::endl;
    return EXIT_FAILURE;
  }

  al_install_keyboard();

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
  auto bar = std::make_unique<BarNode>();
  auto const bar_ptr = bar.get();
  graph.addNode(std::move(pad), "pad");
  graph.addNode(std::move(bar), "barrier");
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

  // Create the window.
  al_set_new_display_flags(ALLEGRO_WINDOWED | ALLEGRO_RESIZABLE);
  al_set_new_display_option(ALLEGRO_COMPATIBLE_DISPLAY, true, ALLEGRO_REQUIRE);
  std::unique_ptr<ALLEGRO_DISPLAY, DisplayClosure> win;
  win.reset(al_create_display(300, 300));
  al_register_event_source(q.get(), al_get_display_event_source(win.get()));

  // Event loop.
  bool done = false, closed = false;
  double window_deadline = al_get_time() + 1.0/60.0;
  while (!(done || closed))
  {
    ALLEGRO_EVENT ev = {};
    double const now = al_get_time();
    double const lower = (window_deadline >= now ? window_deadline - now : 0.0);
    al_wait_for_event_timed(q.get(), &ev, lower);
    switch (ev.type)
    {
    case ALLEGRO_EVENT_AUDIO_STREAM_FRAGMENT:
      {
        // If no stream given, just blindly fill one fragment.
        unsigned const fragment_count = (stream_ptr ? al_get_available_audio_stream_fragments(stream_ptr) : 1);
        for (unsigned j = 0; j < fragment_count; ++j)
          graph.step();
      }
      break;
    case ALLEGRO_EVENT_DISPLAY_CLOSE:
      closed = true;
      break;
    case ALLEGRO_EVENT_DISPLAY_RESIZE:
      al_acknowledge_resize(win.get());
      break;
    }
    done = graph.done();

    if (al_get_time() >= window_deadline && al_event_queue_is_empty(q.get()))
    {
      window_deadline = al_get_time() + 1.0/30.0;
      redraw_window(win.get(), bar_ptr);
    }
  }
  std::cerr << "Done." << std::endl;
  return EXIT_SUCCESS;

}

int main(int argc, char** argv)
{
  return al_run_main(argc, argv, remain);
}
