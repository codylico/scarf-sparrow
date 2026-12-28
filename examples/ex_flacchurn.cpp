
#define ALLEGRO_NO_MAGIC_MAIN

#include "../src/core/util.hpp"
#include "../src/core/graph.hpp"
#include "../src/core/flacstream.hpp"
#include "../src/core/node.hpp"
#include "../src/core/sample.hpp"
#include "../deps/json11-master/json11.hpp"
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
  if (argc < 3)
  {
    std::cerr << "usage: scarfsparrow_ex_flacchurn (in_file) (out_file)" << std::endl;
    return EXIT_FAILURE;
  }
  std::string const flac_file = argv[1];
  std::string const out_file = argv[2];

  Scarf::Graph graph;

  // Make the flac input node.
  auto flac_node = std::make_unique<Scarf::FlacIStreamNode>();
  if (!flac_node->try_open(flac_file))
  {
    std::cerr << "failed to open: " << flac_file << std::endl;
    return EXIT_FAILURE;
  }

  // Make the flac output node.
  auto out_flac_node = std::make_unique<Scarf::FlacOStreamNode>();
  if (!out_flac_node->try_open(out_file))
  {
    std::cerr << "failed to open: " << out_file << std::endl;
    return EXIT_FAILURE;
  }

  // Make the graph.
  auto const channels = static_cast<unsigned short>(flac_node->countOutputs());
  out_flac_node->setChannels(channels);
  graph.addNode(std::move(flac_node), "flac");
  graph.addNode(std::move(out_flac_node), "out");
  for (unsigned short i = 0; i < channels; ++i)
  {
    graph.connect({"flac", i}, {"out",i});
  }
  if (!graph.start(batch_size))
  {
    std::cerr << "Failed to start graph." << std::endl;
    return EXIT_FAILURE;
  }

  // Event loop.
  bool const ok = Scarf::util_runGraph(graph);
  std::cerr << (ok ? "Done." : "Incomplete.") << std::endl;
  return (ok ? EXIT_SUCCESS : EXIT_FAILURE);
}
