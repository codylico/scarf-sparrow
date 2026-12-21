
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
    std::array<int, 32> coeffs = {};
    std::array<int, 32> past = {};
    unsigned char channel_index = 0;
    std::array<std::vector<int>, 2> workbench;
    std::array<std::vector<SampleU32>, 8> stage;
    void reserve();
    unsigned char& wasted() noexcept { return stash[1]; }
    constexpr unsigned char wasted() const { return stash[1]; }
    unsigned char& bitpos() noexcept { return stash[3]; }
    constexpr unsigned char bitpos() const { return stash[3]; }
    unsigned char& bitlen() noexcept { return stash[4]; }
    constexpr unsigned char bitlen() const { return stash[4]; }
    /** @brief Signed non-negative shift needed for predictions. */
    unsigned char& shift() noexcept { return stash[5]; }
    constexpr unsigned char shift() const { return stash[5]; }
    /** @brief Rice code prefix. */
    unsigned char& ricePrefix() noexcept { return stash[2]; }
    constexpr unsigned char ricePrefix() const { return stash[2]; }
    /** @brief Rice code divider. */
    unsigned char& rice() noexcept { return stash[6]; }
    constexpr unsigned char rice() const { return stash[6]; }
    /** @brief Subframe sample divider. */
    unsigned char& fence() noexcept { return stash[7]; }
    constexpr unsigned char fence() const { return stash[7]; }
    /** @brief Rice code length. */
    unsigned char& ricelen() noexcept { return stash[8]; }
    constexpr unsigned char ricelen() const { return stash[8]; }
    /** @return bit depth of warm-up samples */
    constexpr unsigned char warm_bits() const
    {
      return static_cast<unsigned char>(frame.sample_bits - wasted() + channel_is_side(frame.channels, channel_index));
    }
  };

  bool parse(Parser& parser, unsigned char const* ptr, std::size_t len);
}
