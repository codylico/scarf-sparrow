
#define ALLEGRO_NO_MAGIC_MAIN
// TODO: Play a FLAC to a speaker! You're almost there!

#include "../src/flac/parse.hpp"
#include "../src/alleg/stream.hpp"
#include "../src/alleg/util.hpp"
#include "../src/core/graph.hpp"
#include "../src/core/node.hpp"
#include "../src/core/sample.hpp"
#include "../deps/json11-master/json11.hpp"
#include <allegro5/allegro.h>
#include <allegro5/allegro_audio.h>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <optional>
#include <string>
#include <limits>
#include <cstring>
#include <cstdlib>

namespace Flac = ScarfSparrow::Flac;
namespace Scarf = ScarfSparrow;

class RawRing
{
private:
  static constexpr unsigned Limit = 131072;
  std::vector<Scarf::Sample> bits;
  std::size_t wpos = 0;
  std::size_t rpos = 0;
public:
  RawRing()
    : bits(Limit, 0)
  {
  }
  bool empty() const noexcept
  {
    return rpos - wpos < std::numeric_limits<std::size_t>::max()/2;
  }
  void take(Scarf::Flac::SampleU32 const* samples, std::size_t count, std::size_t ) noexcept
  {
    for (std::size_t i = 0; i < count; ++i)
      add_one(samples[i]);
  }
  Scarf::Sample pop() noexcept
  {
    if (empty())
      return 0;
    Scarf::Sample const out = bits[rpos % Limit];
    rpos += 1;
    return out;
  }
private:
  void add_one(Scarf::Flac::SampleU32 x) noexcept
  {
    bits[wpos%Limit] = static_cast<Scarf::Sample>(x>>16);
    wpos += 1;
  }
};

class RawSink : public Flac::Sink
{
public:
  std::array<RawRing, 8> channels;
  unsigned active = 0;
  unsigned hz = 0;
  void take(Flac::SampleU32 const* samples, std::size_t count, std::size_t pos, unsigned channel) override
  {
    channels[channel].take(samples, count, pos);
  }
  void streamInfo(Flac::StreamInfo const& info) override
  {
    active = info.channels;
    hz = info.hz;
  }
};

class FlacIStreamNode : public Scarf::Node
{
private:
  RawSink sink;
  Flac::Parser parser;
  bool end = false;
  std::optional<std::ifstream> stream;
  std::array<unsigned char, 2048> buffer = {};
  unsigned used = 0;
  unsigned total = 0;
public:
  unsigned countInputs() const noexcept override
  {
    return 0;
  }
  Scarf::PortInfo describeInput(unsigned i) const noexcept override
  {
    return {};
  }
  unsigned countOutputs() const noexcept override
  {
    return sink.active;
  }
  Scarf::PortInfo describeOutput(unsigned i) const noexcept override
  {
    return i < sink.active ? Scarf::PortInfo{Scarf::PortType::PCM, 2048} : Scarf::PortInfo{};
  }
  Scarf::NodeEndMark endOfOutput() const noexcept override
  {
    return end ? Scarf::NodeEndMark::Done : Scarf::NodeEndMark::More;
  }
  bool try_open(std::string const& path)
  {
    // Try to open the file.
    stream.emplace(path, std::ios_base::binary);
    if (!*stream)
      return false;
    used = 0;
    total = 0;
    end = false;
    buffer = {};
    return next_frame();
  }

protected:
  bool do_configure(std::string_view json, Scarf::Factory const& factory) override
  {
    std::string err;
    auto cfg = json11::Json::parse(std::string(json), err);
    std::string path;
    if (!err.empty())
      return false;
    else if (cfg.is_string())
      path = cfg.string_value();
    else if (cfg.is_object())
    {
      auto const& obj = cfg.object_items();
      if (auto const it = obj.find("path"); it != obj.end())
        path = it->second.string_value();
      // TODO: More parameters.
    }
    return try_open(path);
  }

  unsigned do_run(std::vector<Scarf::PortInput> const& inputs, std::vector<Scarf::PortOutput> const& outputs,
    Scarf::SampleInfo const& info) noexcept override
  {
    if (end)
      return 0;
    // Dump samples into output ports.
    std::size_t const out_count = outputs.front().size();
    auto const channels = std::min<std::size_t>(outputs.size(), sink.channels.size());
    for (std::size_t i = 0; i < out_count; ++i)
    {
      if (sink.channels.front().empty() && !next_frame())
        return static_cast<unsigned>(i);
      for (std::size_t j = 0; j < channels; ++j)
        outputs[j][i] = sink.channels[j].pop();
    }
    return static_cast<unsigned>(out_count);
  }
  bool next_frame()
  {
    if (end)
      return false;
    parser.frame_latch = true;
    parser.sink_ptr = &sink;
    for (std::size_t i = 0; i < 131073; ++i)
    {
      if (parser.broken() || !parser.frame_latch)
        break;
      if (used >= total)
      {
        total = 0;
        used = 0;
        std::array<char, 2048> countersigned = {};
        stream->read(countersigned.data(), countersigned.size());
        total = static_cast<unsigned>(stream->gcount());
        if (total == 0)
        {
          end = true;
          break;
        }
        std::memcpy(buffer.data(), countersigned.data(), total);
      }
      std::size_t const start = parser.fullpos;
      Flac::parse(parser, buffer.data()+used, total-used);
      used += (parser.fullpos - start);
    }
    return !parser.broken();
  }
};

int main(int argc, char**argv)
{
  constexpr unsigned batch_size = 8192;
  if (argc < 2)
  {
    std::cerr << "usage: scarfsparrow_ex_flacplay (flac_file)" << std::endl;
    return EXIT_FAILURE;
  }
  std::string const flac_file = argv[1];
  al_init();
  Scarf::Uninstaller uninit;
  if (!al_install_audio())
  {
    std::cerr << "Failed to install audio." << std::endl;
    return EXIT_FAILURE;
  }

  auto const q = Scarf::util_makeEventQueue();
  assert(q);
  Scarf::Graph graph;
  auto stream = std::make_unique<Scarf::AllegroStreamNode>(4, batch_size);
  if (!stream)
  {
    std::cerr << "Failed to create audio stream." << std::endl;
    return EXIT_FAILURE;
  }
  auto *const stream_ptr = stream->get();
  al_register_event_source(q.get(), al_get_audio_stream_event_source(stream->get()));

  // Make the voice.
  al_reserve_samples(0);
  al_attach_audio_stream_to_mixer(stream->get(), al_get_default_mixer());

  // Make the flac node.
  auto flac_node = std::make_unique<FlacIStreamNode>();
  if (!flac_node->try_open(flac_file))
  {
    std::cerr << "failed to open: " << flac_file << std::endl;
    return EXIT_FAILURE;
  }

  // Make the graph.
  graph.addNode(std::move(flac_node), "flac");
  graph.addNode(std::move(stream), "al_out");
  graph.connect({"flac", 0}, {"al_out",0});
  graph.connect({"flac", 1}, {"al_out",1});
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
