
#pragma once
#include "api.hpp"
#include <cstddef>

namespace ScarfSparrow::Flac
{
  class Sink
  {
  public:
    virtual void take(SampleU32 const* samples, std::size_t count, std::size_t pos, unsigned channel);
  };
  
  struct Parser : public Transcoder
  {
    Sink* sink_ptr = nullptr;
    std::array<unsigned char, 4> sync_check = {};
  };

  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len);
}
