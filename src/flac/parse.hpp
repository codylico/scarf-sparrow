
#pragma once
#include "api.hpp"
#include <cstddef>

namespace ScarfSparrow::Flac
{
  class Sink
  {
  public:
    virtual void take(SampleU32 const* samples, std::size_t count, std::size_t pos, unsigned channel) = 0;
    virtual void streamInfo(StreamInfo const& info);
    virtual void frameInfo(FrameInfo const& frame);
  };
  
  struct Parser : public Transcoder
  {
    Sink* sink_ptr = nullptr;
    std::array<unsigned char, 4> sync_check = {};
    /** @brief Byte position of first frame. */
    std::size_t first_frame = static_cast<std::size_t>(-1);
  };

  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len);
}
