
#pragma once

#include <vector>
#include <string>
#include <array>

namespace ScarfSparrow::Flac
{
  using SampleU32 = decltype(0xFFffFFffU);
  /** @brief Transcoder machine states. */
  enum class State : unsigned char
  {
    /** @brief Signature. */
    None = 0,
    Signature = 1,
    Sync = 2,
    Broken = 3,
    /** @brief Metadata block header. */
    MetaHeader = 4,
    StreamMeta = 5,
    SeekInfo = 6,
    Padding = 7,
    /** @brief Data state boundary. */
    Data_Line = 8,
    Coded = 9,
    BlockSize = 10,
    Hertz = 11,
    TenHertz = 12,
    PrefixChecksum = 13,
    Subframe_Line = 14,
    SubframeInfix = 15,
    Wasted = 16,
    LinearWarmup = 17,
    /** @brief Bit depth of linear predictor coefficients. */
    CoeffBits = 18,
    /** @brief Signed non-negative shift needed for predictions. */
    RightShift = 19,
    /** @brief Predictor coefficients. */
    Coefficients = 20,
    ResiduePrefix = 21,
    /** @brief Residual parameter. */
    ResidueParameter = 22,
    Fence = 23,
    /** @brief Coded residual. */
    Residue = 24,
    Escape = 25,
    SubframeEnding = 26,
  };

  constexpr State operator+(State a, int b)
  {
    return static_cast<State>(static_cast<int>(a) + b);
  }

  struct StreamInfo
  {
    unsigned short min_block = 16;
    unsigned short max_block = 65535;
    unsigned char channels = 1;
    unsigned char sample_bits = 16;
    unsigned min_frame = 0;
    unsigned max_frame = 0;
    unsigned hz = 0;
    std::size_t sample_total = 0;
    std::array<unsigned char, 16> md5 = {};
    std::string md5_string() const;
  };

  struct SeekPoint
  {
    std::size_t target = static_cast<std::size_t>(-1);
    unsigned long long offset = 0;
    unsigned short frame_samples = 0;
  };

  enum class FrameChannels : unsigned char
  {
    Mono = 0,
    Stereo,
    Three,
    Four,
    Five,
    Six,
    Seven,
    Eight,
    LeftSide,
    SideRight,
    MidSide,
    MAX
  };
  constexpr bool channel_is_side(FrameChannels ch, unsigned index)
  {
    switch (ch)
    {
    case FrameChannels::MidSide:
    case FrameChannels::LeftSide:
      return index == 1;
    case FrameChannels::SideRight:
      return index == 0;
    default:
      return false;
    }
  }

  constexpr unsigned channel_count(FrameChannels ch)
  {
    switch (ch)
    {
    case FrameChannels::MidSide:
    case FrameChannels::LeftSide:
    case FrameChannels::SideRight:
      return 2;
    default:
      return static_cast<unsigned>(ch) + 1;
    }
  }

  struct FrameInfo
  {
    /** @brief Byte position within full stream. */
    std::size_t fullpos = static_cast<std::size_t>(-1);
    unsigned short block_size = 0;
    FrameChannels channels = FrameChannels::MAX;
    unsigned char sample_bits = 0;
    unsigned hz = 0;
    std::size_t coded = 0;

    SampleU32 extend(SampleU32 u32) const noexcept;
    SampleU32 shrink(SampleU32 u32) const noexcept;
  };

  SampleU32 frame_extend(SampleU32 u32, int sample_bits) noexcept;

  struct Transcoder
  {
    State state = {};
    bool last = false;
    bool metalast = false;
    /** @brief Set to true to pause parsing before a frame; auto resets to false. */
    bool frame_latch = false;
    unsigned char sync_crc = 0;
    unsigned char channel_index = 0;
    unsigned pos = 0;
    unsigned length = 0;
    StreamInfo info;
    FrameInfo frame;
    /** @brief Byte position within full stream. */
    std::size_t fullpos = 0;
    std::size_t sample_pos = 0;
    std::array<unsigned char, 18> stash = {};
    std::vector<SeekPoint> seeks;

    /** @brief Byte position of first frame. */
    std::size_t first_frame = static_cast<std::size_t>(-1);
    std::array<int, 32> coeffs = {};
    std::array<int, 32> past = {};
    std::array<std::vector<SampleU32>, 8> stage;

    State trap() noexcept
    {
      state = State::Broken;
      return State::Broken;
    }
    constexpr bool broken() const { return state == State::Broken; }
    void cycleSyncSum(unsigned char ch) noexcept;
    void cycleFootSum(unsigned char ch) noexcept;
    /** @brief Ensure space on the stage for samples. */
    void reserve();
  };


  std::string_view channel_to_string(FrameChannels ch) noexcept;
}
