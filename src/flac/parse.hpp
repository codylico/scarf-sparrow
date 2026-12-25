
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
    /** @brief Rice code divider. */
    unsigned char& rice() noexcept { return stash[6]; }
    constexpr unsigned char rice() const { return stash[6]; }
    /** @brief Subframe sample divider. */
    unsigned char& fence() noexcept { return stash[7]; }
    constexpr unsigned char fence() const { return stash[7]; }
    /** @brief Rice code length. */
    unsigned char& ricelen() noexcept { return stash[8]; }
    constexpr unsigned char ricelen() const { return stash[8]; }
  };

  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len);
}
