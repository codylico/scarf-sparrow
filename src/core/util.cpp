
#include "util.hpp"
#include "graph.hpp"

namespace ScarfSparrow
{
  bool util_runGraph(Graph& g, std::size_t max_iters)
  {
    for (std::size_t i = 0; i < max_iters; ++i)
    {
      g.step();
      if (g.done())
        return true;
    }
    return false;
  }
}
