
#pragma once
#include <cstddef>

namespace ScarfSparrow
{
  class Graph;

  bool util_runGraph(Graph& g, std::size_t max_iters = static_cast<std::size_t>(-1));
}
