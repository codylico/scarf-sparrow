
#define ALLEGRO_NO_MAGIC_MAIN
// TODO: Play a FLAC to a speaker! You're almost there!

#include "../src/alleg/stream.hpp"
#include "../src/alleg/util.hpp"
#include "../src/core/graph.hpp"
#include "../src/core/flacstream.hpp"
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
  al_register_event_source(q.get(), al_get_audio_stream_event_source(stream->get()));

  // Make the voice.
  al_reserve_samples(0);
  al_attach_audio_stream_to_mixer(stream->get(), al_get_default_mixer());

  // Make the flac node.
  auto flac_node = std::make_unique<Scarf::FlacIStreamNode>();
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
  Scarf::util_runEventQueue(graph, q.get());
  std::cerr << "Done." << std::endl;
  return EXIT_SUCCESS;
}
